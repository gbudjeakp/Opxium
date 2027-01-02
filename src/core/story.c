#include "opxium/story.h"
#include "opxium/assets.h"
#include "opxium/engine.h"
#include "opxium/project.h"
#include "opxium/save.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ── What a file becomes ───────────────────────────────────────────────────────

typedef enum { ITEM_TEXT, ITEM_EFFECT, ITEM_GOTO, ITEM_CHOICE, ITEM_COMMAND } ItemKind;

typedef struct {
    ItemKind kind;
    int      line;          // in the file, for messages
    char*    cond;          // shown or done only when true; NULL for always
    char*    speaker;       // ITEM_TEXT
    char*    text;          // ITEM_TEXT, ITEM_CHOICE, ITEM_COMMAND
    char*    effects;       // ITEM_EFFECT, ITEM_CHOICE
    char*    target;        // ITEM_GOTO, ITEM_CHOICE
    char*    elseTarget;    // ITEM_CHOICE with a check that fails
    char*    needs;         // ITEM_CHOICE
    char*    skill;         // ITEM_CHOICE with a check
    char*    difficulty;
    bool     once;
} Item;

typedef struct {
    char* name;
    Item* items;
    int   count, capacity;
} Passage;

typedef struct {
    char*  name;
    double value;
} Var;

typedef struct {
    Var* items;
    int  count, capacity;
} Vars;

typedef struct {
    char* speaker;
    char* text;
} Line;

typedef struct {
    char*       text;
    const Item* item;
    bool        enabled;
    float       chance;
} Choice;

struct OPXStory {
    Passage* passages;
    int      passageCount;
    char     path[1024];
    uint64_t stamp;
    char     name[128];
    char     error[512];

    Vars     vars, snapshot;     // the numbers now, and when the passage on screen was reached
    int      current;            // passage on screen (after any "->")
    int      screen;             // the passage the screen started with
    bool     ended;

    Line*    lines;
    int      lineCount, lineCapacity;
    Choice*  choices;
    int      choiceCount, choiceCapacity;

    OPXStats*  stats;
    OPXRandom* rng;
    OPXCheck   check;
    bool       hasCheck;

    void     (*command)(const char* command, void* data);
    _Alignas(max_align_t) char commandData[64];
    char**     waiting;      // commands of the screen, run once it is complete
    int        waitingCount;
    bool       quiet;        // the screen is shown again: its commands have been done
};

// ── Small helpers ─────────────────────────────────────────────────────────────

static char* copy_range(const char* start, const char* end) {
    while (start < end && isspace((unsigned char)*start)) start++;
    while (end > start && isspace((unsigned char)end[-1])) end--;
    size_t n = (size_t)(end - start);
    char* s = malloc(n + 1);
    if (!s) return NULL;
    memcpy(s, start, n);
    s[n] = '\0';
    return s;
}

static char* copy_text(const char* s) { return s ? copy_range(s, s + strlen(s)) : NULL; }

static bool starts_with(const char* s, const char* prefix) { return strncmp(s, prefix, strlen(prefix)) == 0; }

static void fail(OPXStory* st, int line, const char* format, ...) {
    if (st->error[0]) return;   // the first mistake is the one to fix
    char message[384];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    snprintf(st->error, sizeof(st->error), "%s:%d: %s", st->name, line, message);
    fprintf(stderr, "[Opxium Story] %s\n", st->error);
}

static void free_item(Item* it) {
    free(it->cond); free(it->speaker); free(it->text); free(it->effects); free(it->target);
    free(it->elseTarget); free(it->needs); free(it->skill); free(it->difficulty);
}

static void free_passages(Passage* ps, int count) {
    for (int i = 0; i < count; i++) {
        for (int j = 0; j < ps[i].count; j++) free_item(&ps[i].items[j]);
        free(ps[i].items);
        free(ps[i].name);
    }
    free(ps);
}

static void vars_clear(Vars* v) {
    for (int i = 0; i < v->count; i++) free(v->items[i].name);
    v->count = 0;
}

static void vars_free(Vars* v) {
    vars_clear(v);
    free(v->items);
    memset(v, 0, sizeof(*v));
}

static Var* vars_find(const Vars* v, const char* name) {
    for (int i = 0; i < v->count; i++)
        if (strcmp(v->items[i].name, name) == 0) return &v->items[i];
    return NULL;
}

static void vars_set(Vars* v, const char* name, double value) {
    Var* found = vars_find(v, name);
    if (found) { found->value = value; return; }
    if (v->count == v->capacity) {
        int bigger = v->capacity ? v->capacity * 2 : 32;
        Var* grown = realloc(v->items, sizeof(Var) * (size_t)bigger);
        if (!grown) return;
        v->items = grown;
        v->capacity = bigger;
    }
    char* copy = copy_text(name);
    if (!copy) return;
    v->items[v->count++] = (Var){copy, value};
}

static void vars_copy(Vars* to, const Vars* from) {
    vars_clear(to);
    for (int i = 0; i < from->count; i++) vars_set(to, from->items[i].name, from->items[i].value);
}

static int find_passage(const Passage* ps, int count, const char* name) {
    for (int i = 0; i < count; i++)
        if (strcmp(ps[i].name, name) == 0) return i;
    return -1;
}

// ── Values and conditions ─────────────────────────────────────────────────────

typedef struct {
    OPXStory*   story;
    const char* p;
    bool        bad;
} Expr;

static void skip_space(Expr* e) { while (isspace((unsigned char)*e->p)) e->p++; }

static bool is_name_char(char c) { return isalnum((unsigned char)c) || c == '_' || c == '.'; }

// A word, but only as a whole word ("and" in "android" is not one)
static bool take_word(Expr* e, const char* word) {
    skip_space(e);
    size_t n = strlen(word);
    if (strncmp(e->p, word, n) == 0 && !is_name_char(e->p[n])) { e->p += n; return true; }
    return false;
}

static bool take(Expr* e, const char* symbol) {
    skip_space(e);
    size_t n = strlen(symbol);
    if (strncmp(e->p, symbol, n) == 0) { e->p += n; return true; }
    return false;
}

static double lookup(const OPXStory* st, const char* name) {
    if (strcmp(name, "true") == 0) return 1;
    if (strcmp(name, "false") == 0) return 0;
    const Var* v = vars_find(&st->vars, name);
    if (v) return v->value;
    if (st->stats && opx_stat_has(st->stats, name)) return opx_stat(st->stats, name);
    char seen[160];
    snprintf(seen, sizeof(seen), "#%s", name);
    v = vars_find(&st->vars, seen);
    return v ? v->value : 0.0;
}

static double parse_or(Expr* e);

static double parse_primary(Expr* e) {
    skip_space(e);
    if (take(e, "(")) {
        double v = parse_or(e);
        if (!take(e, ")")) e->bad = true;
        return v;
    }
    if (isdigit((unsigned char)*e->p) || (*e->p == '.' && isdigit((unsigned char)e->p[1]))) {
        char* end;
        double v = strtod(e->p, &end);
        e->p = end;
        return v;
    }
    if (is_name_char(*e->p)) {
        char name[128];
        size_t n = 0;
        while (is_name_char(*e->p)) {
            if (n + 1 < sizeof(name)) name[n++] = *e->p;
            e->p++;
        }
        name[n] = '\0';
        if (take(e, "(")) {   // a function
            double args[4] = {0};
            int count = 0;
            if (!take(e, ")")) {
                do {
                    double a = parse_or(e);
                    if (count < 4) args[count++] = a;
                } while (take(e, ","));
                if (!take(e, ")")) e->bad = true;
            }
            if (strcmp(name, "random") == 0 && count == 2) {
                OPXRandom* rng = e->story && e->story->rng ? e->story->rng : opx_rand_shared();
                return (double)opx_random_int(rng, (int)args[0], (int)args[1]);
            }
            if (strcmp(name, "min") == 0 && count == 2) return fmin(args[0], args[1]);
            if (strcmp(name, "max") == 0 && count == 2) return fmax(args[0], args[1]);
            if (strcmp(name, "floor") == 0 && count == 1) return floor(args[0]);
            if (strcmp(name, "abs") == 0 && count == 1) return fabs(args[0]);
            e->bad = true;
            return 0;
        }
        return e->story ? lookup(e->story, name) : 0.0;
    }
    e->bad = true;
    return 0;
}

static double parse_unary(Expr* e) {
    if (take(e, "-")) return -parse_unary(e);
    if (take(e, "+")) return parse_unary(e);
    return parse_primary(e);
}

static double parse_product(Expr* e) {
    double v = parse_unary(e);
    for (;;) {
        if (take(e, "*")) v *= parse_unary(e);
        else if (take(e, "/")) { double d = parse_unary(e); v = d != 0 ? v / d : 0; }
        else if (take(e, "%")) { double d = parse_unary(e); v = d != 0 ? fmod(v, d) : 0; }
        else return v;
    }
}

static double parse_sum(Expr* e) {
    double v = parse_product(e);
    for (;;) {
        if (take(e, "+")) v += parse_product(e);
        else if (take(e, "-")) v -= parse_product(e);
        else return v;
    }
}

static double parse_compare(Expr* e) {
    double v = parse_sum(e);
    if (take(e, "==")) return v == parse_sum(e);
    if (take(e, "!=")) return v != parse_sum(e);
    if (take(e, "<=")) return v <= parse_sum(e);
    if (take(e, ">=")) return v >= parse_sum(e);
    if (take(e, "<"))  return v <  parse_sum(e);
    if (take(e, ">"))  return v >  parse_sum(e);
    return v;
}

static double parse_not(Expr* e) {
    if (take_word(e, "not")) return parse_not(e) == 0;
    skip_space(e);
    if (e->p[0] == '!' && e->p[1] != '=') { e->p++; return parse_not(e) == 0; }
    return parse_compare(e);
}

static double parse_and(Expr* e) {
    double v = parse_not(e);
    while (take_word(e, "and") || take(e, "&&")) {
        double r = parse_not(e);
        v = (v != 0 && r != 0);
    }
    return v;
}

static double parse_or(Expr* e) {
    double v = parse_and(e);
    while (take_word(e, "or") || take(e, "||")) {
        double r = parse_and(e);
        v = (v != 0 || r != 0);
    }
    return v;
}

// story may be NULL to only see whether it is written correctly
static double evaluate(OPXStory* st, const char* text, bool* ok) {
    Expr e = {st, text, false};
    double v = parse_or(&e);
    skip_space(&e);
    if (*e.p) e.bad = true;
    if (ok) *ok = !e.bad;
    return e.bad ? 0.0 : v;
}

static bool condition(OPXStory* st, const char* cond) { return !cond || evaluate(st, cond, NULL) != 0; }

// The place a value is kept: a stat if one has that name, otherwise the story's own numbers
static void assign(OPXStory* st, const char* name, char op, double value) {
    bool isStat = st->stats && opx_stat_has(st->stats, name) && !vars_find(&st->vars, name);
    double now = lookup(st, name);
    double next = op == '+' ? now + value : op == '-' ? now - value : op == '*' ? now * value :
                  op == '/' ? (value != 0 ? now / value : now) : value;
    if (isStat) opx_stat_change(st->stats, name, next - opx_stat(st->stats, name));
    else vars_set(&st->vars, name, next);
}

// "a = 1, b += 2". Splits at commas outside brackets. With st NULL only checks it.
static bool run_effects(OPXStory* st, const char* text) {
    const char* p = text;
    while (*p) {
        const char* end = p;
        int depth = 0;
        while (*end && !(depth == 0 && *end == ',')) {
            if (*end == '(') depth++;
            if (*end == ')') depth--;
            end++;
        }
        char* part = copy_range(p, end);
        if (!part) return false;
        char* q = part;
        while (is_name_char(*q)) q++;
        char name[128];
        snprintf(name, sizeof(name), "%.*s", (int)(q - part), part);
        while (isspace((unsigned char)*q)) q++;
        char op = '=';
        if ((q[0] == '+' || q[0] == '-' || q[0] == '*' || q[0] == '/') && q[1] == '=') { op = q[0]; q += 2; }
        else if (q[0] == '=' && q[1] != '=') q += 1;
        else op = 0;
        bool ok = op != 0 && name[0] != '\0';
        double value = ok ? evaluate(st, q, &ok) : 0;
        if (ok && st) assign(st, name, op, value);
        free(part);
        if (!ok) return false;
        p = *end ? end + 1 : end;
    }
    return true;
}

// ── Reading a file ────────────────────────────────────────────────────────────

static Item* add_item(Passage* p) {
    if (p->count == p->capacity) {
        int bigger = p->capacity ? p->capacity * 2 : 8;
        Item* grown = realloc(p->items, sizeof(Item) * (size_t)bigger);
        if (!grown) return NULL;
        p->items = grown;
        p->capacity = bigger;
    }
    Item* it = &p->items[p->count++];
    memset(it, 0, sizeof(*it));
    return it;
}

static void check_expression(OPXStory* st, int line, const char* text, const char* what) {
    bool ok = false;
    evaluate(NULL, text, &ok);
    if (!ok) fail(st, line, "cannot read the %s \"%s\"", what, text);
}

static void parse_choice(OPXStory* st, Item* it, const char* s, int line) {
    it->kind = ITEM_CHOICE;
    const char* p = s;
    while (*p && *p != '[' && !starts_with(p, "->")) p++;
    it->text = copy_range(s, p);
    while (*p) {
        while (isspace((unsigned char)*p)) p++;
        if (*p == '[') {
            const char* close = strchr(p, ']');
            if (!close) { fail(st, line, "a [ without a ]"); return; }
            char* part = copy_range(p + 1, close);
            if (!part) return;
            if (starts_with(part, "if ")) {
                it->cond = copy_text(part + 3);
                check_expression(st, line, it->cond, "condition");
            } else if (starts_with(part, "needs ")) {
                it->needs = copy_text(part + 6);
                check_expression(st, line, it->needs, "condition");
            } else if (part[0] == '~') {
                it->effects = copy_text(part + 1);
                if (!run_effects(NULL, it->effects)) fail(st, line, "cannot read the changes \"%s\"", it->effects);
            } else if (starts_with(part, "check ")) {
                char* vs = strstr(part, " vs ");
                if (!vs) fail(st, line, "a check is written [check skill vs difficulty]");
                else {
                    it->skill = copy_range(part + 6, vs);
                    it->difficulty = copy_text(vs + 4);
                    check_expression(st, line, it->skill, "skill");
                    check_expression(st, line, it->difficulty, "difficulty");
                }
            } else if (strcmp(part, "once") == 0) {
                it->once = true;
            } else {
                fail(st, line, "[%s] is not something a choice can have (if, needs, ~, check, once)", part);
            }
            free(part);
            p = close + 1;
        } else if (starts_with(p, "->")) {
            p += 2;
            const char* elseAt = strstr(p, " else ");
            const char* end = elseAt ? elseAt : p + strlen(p);
            it->target = copy_range(p, end);
            if (elseAt) it->elseTarget = copy_text(elseAt + 6);
            break;
        } else if (*p) {
            fail(st, line, "a choice ends with -> and where it leads");
            return;
        }
    }
    if (!it->target || !it->target[0]) fail(st, line, "the choice \"%s\" does not say where it leads (-> name)", it->text ? it->text : "");
    if (it->elseTarget && !it->skill) fail(st, line, "\"else\" is for a choice with a [check]");
}

static char* join_conditions(const char* a, const char* b) {
    if (!a) return copy_text(b);
    size_t n = strlen(a) + strlen(b) + 16;
    char* s = malloc(n);
    if (s) snprintf(s, n, "(%s) and (%s)", a, b);
    return s;
}

static void parse_body(OPXStory* st, Passage* p, const char* s, int line, const char* cond) {
    if (starts_with(s, "if ")) {
        const char* colon = strchr(s, ':');
        if (!colon) { fail(st, line, "\"if\" needs a colon: if gold > 5: text"); return; }
        char* c = copy_range(s + 3, colon);
        char* both = c ? join_conditions(cond, c) : NULL;
        if (c) check_expression(st, line, c, "condition");
        const char* rest = colon + 1;
        while (isspace((unsigned char)*rest)) rest++;
        if (both) parse_body(st, p, rest, line, both);
        free(c);
        free(both);
        return;
    }
    Item* it = add_item(p);
    if (!it) return;
    it->line = line;
    it->cond = cond ? copy_text(cond) : NULL;
    if (s[0] == '~') {
        it->kind = ITEM_EFFECT;
        it->effects = copy_text(s + 1);
        if (!run_effects(NULL, it->effects)) fail(st, line, "cannot read the changes \"%s\"", it->effects);
    } else if (s[0] == '!') {
        it->kind = ITEM_COMMAND;
        it->text = copy_text(s + 1);
    } else if (starts_with(s, "->")) {
        it->kind = ITEM_GOTO;
        it->target = copy_text(s + 2);
    } else if (s[0] == '*' && (s[1] == ' ' || s[1] == '\t')) {
        char* own = it->cond;
        it->cond = NULL;
        parse_choice(st, it, s + 1, line);
        if (own) {   // "if a: * choice [if b]" needs both
            char* both = join_conditions(own, it->cond ? it->cond : "1");
            free(it->cond);
            free(own);
            it->cond = both;
        }
    } else {
        it->kind = ITEM_TEXT;
        const char* colon = s[0] == '@' ? strchr(s, ':') : NULL;
        if (colon) {
            it->speaker = copy_range(s + 1, colon);
            it->text = copy_text(colon + 1);
        } else {
            it->text = copy_text(s);
        }
    }
}

// Every "->" leads somewhere that exists
static void check_targets(OPXStory* st, Passage* ps, int count) {
    for (int i = 0; i < count; i++)
        for (int j = 0; j < ps[i].count; j++) {
            const Item* it = &ps[i].items[j];
            const char* targets[2] = {it->target, it->elseTarget};
            for (int k = 0; k < 2; k++)
                if (targets[k] && strcmp(targets[k], "END") != 0 && find_passage(ps, count, targets[k]) < 0)
                    fail(st, it->line, "there is no passage called \"%s\"", targets[k]);
        }
}

// Fills ps from text. False, with st->error set, if the text has mistakes.
static bool parse_text(OPXStory* st, const char* text, Passage** out, int* outCount) {
    Passage* ps = NULL;
    int count = 0, capacity = 0;
    st->error[0] = '\0';
    int line = 0;
    const char* p = text;
    while (*p) {
        line++;
        const char* end = strchr(p, '\n');
        if (!end) end = p + strlen(p);
        char* s = copy_range(p, end);
        p = *end ? end + 1 : end;
        if (!s) continue;
        size_t n = strlen(s);
        if (n && s[n - 1] == '\r') s[--n] = '\0';
        if (n == 0 || starts_with(s, "//")) { free(s); continue; }

        bool header = starts_with(s, "==");
        if (header || count == 0) {   // text before any "==" is a passage called "start"
            if (count == capacity) {
                capacity = capacity ? capacity * 2 : 16;
                Passage* grown = realloc(ps, sizeof(Passage) * (size_t)capacity);
                if (!grown) { free(s); break; }
                ps = grown;
            }
            Passage* np = &ps[count++];
            memset(np, 0, sizeof(*np));
            if (header) {
                const char* a = s;
                while (*a == '=') a++;
                const char* b = s + n;
                while (b > a && (b[-1] == '=' || isspace((unsigned char)b[-1]))) b--;
                np->name = copy_range(a, b);
                if (!np->name || !np->name[0]) fail(st, line, "a passage needs a name: == name");
                else if (find_passage(ps, count - 1, np->name) >= 0) fail(st, line, "there are two passages called \"%s\"", np->name);
                for (const char* c = np->name ? np->name : ""; *c; c++)
                    if (!is_name_char(*c)) { fail(st, line, "a passage name has only letters, digits and _"); break; }
                free(s);
                continue;
            }
            np->name = copy_text("start");
        }
        parse_body(st, &ps[count - 1], s, line, NULL);
        free(s);
    }
    if (count == 0) fail(st, 1, "the story has no passages");
    if (!st->error[0]) check_targets(st, ps, count);
    if (st->error[0]) {
        free_passages(ps, count);
        return false;
    }
    *out = ps;
    *outCount = count;
    return true;
}

// ── Playing ───────────────────────────────────────────────────────────────────

static void clear_screen(OPXStory* st) {
    for (int i = 0; i < st->lineCount; i++) { free(st->lines[i].speaker); free(st->lines[i].text); }
    for (int i = 0; i < st->choiceCount; i++) free(st->choices[i].text);
    st->lineCount = st->choiceCount = 0;
}

// "{gold} gold" with the values put in
static char* fill_in(OPXStory* st, const char* text) {
    size_t capacity = strlen(text) + 64, n = 0;
    char* out = malloc(capacity);
    if (!out) return NULL;
    for (const char* p = text; *p;) {
        char piece[64];
        const char* add = NULL;
        size_t addLen = 0;
        const char* close = *p == '{' ? strchr(p, '}') : NULL;
        if (close) {
            char* expr = copy_range(p + 1, close);
            bool ok = false;
            double v = expr ? evaluate(st, expr, &ok) : 0;
            free(expr);
            if (ok) {
                snprintf(piece, sizeof(piece), "%.10g", v);
                add = piece;
                addLen = strlen(piece);
                p = close + 1;
            }
        }
        if (!add) { add = p; addLen = 1; p++; }
        if (n + addLen + 1 > capacity) {
            capacity = (n + addLen + 1) * 2;
            char* grown = realloc(out, capacity);
            if (!grown) { free(out); return NULL; }
            out = grown;
        }
        memcpy(out + n, add, addLen);
        n += addLen;
    }
    out[n] = '\0';
    return out;
}

static void add_line(OPXStory* st, const char* speaker, const char* text) {
    if (st->lineCount == st->lineCapacity) {
        int bigger = st->lineCapacity ? st->lineCapacity * 2 : 16;
        Line* grown = realloc(st->lines, sizeof(Line) * (size_t)bigger);
        if (!grown) return;
        st->lines = grown;
        st->lineCapacity = bigger;
    }
    st->lines[st->lineCount++] = (Line){speaker ? fill_in(st, speaker) : NULL, fill_in(st, text)};
}

static void once_key(const OPXStory* st, const Item* it, char* out, size_t capacity) {
    snprintf(out, capacity, "!%s/%s", st->passages[st->current].name, it->text ? it->text : "");
}

static void add_choice(OPXStory* st, const Item* it) {
    char key[256];
    if (it->once) {
        once_key(st, it, key, sizeof(key));
        if (vars_find(&st->vars, key)) return;
    }
    if (st->choiceCount == st->choiceCapacity) {
        int bigger = st->choiceCapacity ? st->choiceCapacity * 2 : 8;
        Choice* grown = realloc(st->choices, sizeof(Choice) * (size_t)bigger);
        if (!grown) return;
        st->choices = grown;
        st->choiceCapacity = bigger;
    }
    Choice* c = &st->choices[st->choiceCount++];
    c->item    = it;
    c->text    = fill_in(st, it->text ? it->text : "");
    c->enabled = condition(st, it->needs);
    c->chance  = it->skill ? opx_check_chance(evaluate(st, it->skill, NULL), evaluate(st, it->difficulty, NULL)) : -1.0f;
}

static void add_command(OPXStory* st, const char* text) {
    if (!st->command || st->quiet) return;
    char** grown = realloc(st->waiting, sizeof(char*) * (size_t)(st->waitingCount + 1));
    if (!grown) return;
    st->waiting = grown;
    st->waiting[st->waitingCount] = fill_in(st, text);
    if (st->waiting[st->waitingCount]) st->waitingCount++;
}

// Runs a passage from its top. Lines and choices add to what is on screen.
static void run_passage(OPXStory* st, int index) {
    for (int hops = 0; hops < 100 && index >= 0; hops++) {
        st->current = index;
        const Passage* p = &st->passages[index];
        char seen[160];
        snprintf(seen, sizeof(seen), "#%s", p->name);
        const Var* visits = vars_find(&st->vars, seen);
        vars_set(&st->vars, seen, (visits ? visits->value : 0) + 1);
        int next = -1;
        for (int i = 0; i < p->count && next < 0 && !st->ended; i++) {
            const Item* it = &p->items[i];
            if (!condition(st, it->cond)) continue;
            switch (it->kind) {
                case ITEM_TEXT:   add_line(st, it->speaker, it->text); break;
                case ITEM_EFFECT: run_effects(st, it->effects); break;
                case ITEM_CHOICE: add_choice(st, it); break;
                case ITEM_COMMAND: add_command(st, it->text); break;
                case ITEM_GOTO:
                    if (strcmp(it->target, "END") == 0) st->ended = true;
                    else next = find_passage(st->passages, st->passageCount, it->target);
                    break;
            }
        }
        if (next >= 0) {   // choices before a "->" are dropped: the story moved on
            for (int i = 0; i < st->choiceCount; i++) free(st->choices[i].text);
            st->choiceCount = 0;
        }
        index = next;
    }
    if (st->choiceCount == 0) st->ended = true;
}

static void show(OPXStory* st, int index) {
    clear_screen(st);
    st->ended  = false;
    st->screen = index;
    vars_copy(&st->snapshot, &st->vars);
    run_passage(st, index);
    // Only now, because a command may choose, or go to another passage
    char** commands = st->waiting;
    const int count = st->waitingCount;
    st->waiting = NULL;
    st->waitingCount = 0;
    for (int i = 0; i < count; i++) {
        st->command(commands[i], st->commandData);
        free(commands[i]);
    }
    free(commands);
}

static void show_again(OPXStory* st, int index) {
    st->quiet = true;
    show(st, index);
    st->quiet = false;
}

// ── The public side ───────────────────────────────────────────────────────────

static OPXStory* make_story(const char* text, const char* name) {
    OPXStory* st = calloc(1, sizeof(OPXStory));
    if (!st) return NULL;
    snprintf(st->name, sizeof(st->name), "%s", name ? name : "story");
    if (!parse_text(st, text, &st->passages, &st->passageCount)) {
        fprintf(stderr, "[Opxium Story] %s was not loaded\n", st->name);
        free(st);
        return NULL;
    }
    show(st, 0);
    return st;
}

OPXStory* opx_story_parse(const char* text, const char* name) {
    return text ? make_story(text, name) : NULL;
}

static char* read_file(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* text = size >= 0 ? malloc((size_t)size + 1) : NULL;
    if (text) {
        size_t got = fread(text, 1, (size_t)size, f);
        text[got] = '\0';
    }
    fclose(f);
    return text;
}

OPXStory* opx_story_load(const char* path) {
    char* text = path ? read_file(path) : NULL;
    if (!text) {
        fprintf(stderr, "[Opxium Story] Cannot read %s\n", path ? path : "(no path)");
        return NULL;
    }
    const char* base = strrchr(path, '/');
    OPXStory* st = make_story(text, base ? base + 1 : path);
    free(text);
    if (st) {
        snprintf(st->path, sizeof(st->path), "%s", path);
        st->stamp = opx_assets_stamp(path);
    }
    return st;
}

OPXStory* opx_story_open(OpxiumEngine* engine, const char* relative) {
    char path[OPX_PATH_MAX];
    if (!engine || !opx_project_resolve(&engine->project, OPX_DIR_ASSETS, relative, path, sizeof(path))) {
        fprintf(stderr, "[Opxium Story] Bad story path %s\n", relative ? relative : "(none)");
        return NULL;
    }
    return opx_story_load(path);
}

void opx_story_free(OPXStory* st) {
    if (!st) return;
    clear_screen(st);
    free(st->lines);
    free(st->choices);
    free_passages(st->passages, st->passageCount);
    vars_free(&st->vars);
    vars_free(&st->snapshot);
    free(st);
}

void opx_story_use_commands(OPXStory* st, void (*fn)(const char* command, void* data), const void* data, size_t size) {
    if (!st || size > sizeof(st->commandData)) return;
    st->command = fn;
    if (data) memcpy(st->commandData, data, size);
    // The passage on screen was shown before anyone listened
    const Passage* p = st->screen >= 0 && st->screen < st->passageCount ? &st->passages[st->screen] : NULL;
    for (int i = 0; fn && p && i < p->count; i++) {
        const Item* it = &p->items[i];
        if (it->kind != ITEM_COMMAND || !condition(st, it->cond)) continue;
        char* text = fill_in(st, it->text);
        if (text) fn(text, st->commandData);
        free(text);
    }
}

const char* opx_story_error(const OPXStory* st) { return st ? st->error : ""; }

void opx_story_use_stats(OPXStory* st, OPXStats* stats) {
    if (!st) return;
    st->stats = stats;
    vars_copy(&st->vars, &st->snapshot);   // values on screen may come from the stats now
    show(st, st->screen);
}

void opx_story_use_random(OPXStory* st, OPXRandom* rng) { if (st) st->rng = rng; }

int opx_story_line_count(const OPXStory* st) { return st ? st->lineCount : 0; }

OPXStoryLine opx_story_line(const OPXStory* st, int index) {
    if (!st || index < 0 || index >= st->lineCount) return (OPXStoryLine){NULL, ""};
    return (OPXStoryLine){st->lines[index].speaker, st->lines[index].text ? st->lines[index].text : ""};
}

int opx_story_choice_count(const OPXStory* st) { return st ? st->choiceCount : 0; }

OPXStoryChoice opx_story_choice(const OPXStory* st, int index) {
    if (!st || index < 0 || index >= st->choiceCount) return (OPXStoryChoice){"", false, NULL, -1.0f};
    const Choice* c = &st->choices[index];
    return (OPXStoryChoice){c->text ? c->text : "", c->enabled, c->item->needs, c->chance};
}

const char* opx_story_passage(const OPXStory* st) {
    return st && st->passageCount ? st->passages[st->current].name : "";
}

bool opx_story_ended(const OPXStory* st) { return !st || st->ended; }

bool opx_story_last_check(const OPXStory* st, OPXCheck* out) {
    if (!st || !st->hasCheck) return false;
    if (out) *out = st->check;
    return true;
}

bool opx_story_choose(OPXStory* st, int index) {
    if (!st || index < 0 || index >= st->choiceCount || !st->choices[index].enabled) return false;
    const Item* it = st->choices[index].item;
    if (it->once) {
        char key[256];
        once_key(st, it, key, sizeof(key));
        vars_set(&st->vars, key, 1);
    }
    if (it->effects) run_effects(st, it->effects);
    const char* target = it->target;
    st->hasCheck = false;
    if (it->skill) {
        st->check = opx_check_odds(st->rng, st->choices[index].chance);
        st->hasCheck = true;
        vars_set(&st->vars, "check", st->check.success ? 1 : 0);
        if (!st->check.success && it->elseTarget) target = it->elseTarget;
    }
    if (strcmp(target, "END") == 0) {
        clear_screen(st);
        st->ended = true;
        return true;
    }
    int next = find_passage(st->passages, st->passageCount, target);
    if (next < 0) return false;
    show(st, next);
    return true;
}

bool opx_story_go(OPXStory* st, const char* passage) {
    int index = st && passage ? find_passage(st->passages, st->passageCount, passage) : -1;
    if (index < 0) return false;
    show(st, index);
    return true;
}

void opx_story_restart(OPXStory* st) {
    if (!st) return;
    vars_clear(&st->vars);
    st->hasCheck = false;
    show(st, 0);
}

double opx_story_get(const OPXStory* st, const char* name) { return st && name ? lookup(st, name) : 0.0; }

// Set from outside the story, so it outlasts showing the passage again (reloads, new stats)
void opx_story_set(OPXStory* st, const char* name, double value) {
    if (!st || !name) return;
    assign(st, name, '=', value);
    if (!(st->stats && opx_stat_has(st->stats, name) && !vars_find(&st->vars, name)))
        vars_set(&st->snapshot, name, value);
}

double opx_story_eval(OPXStory* st, const char* expression) {
    return expression ? evaluate(st, expression, NULL) : 0.0;
}

bool opx_story_reload_if_changed(OPXStory* st) {
    if (!st || !st->path[0]) return false;
    uint64_t stamp = opx_assets_stamp(st->path);
    if (stamp == 0 || stamp == st->stamp) return false;
    st->stamp = stamp;
    char* text = read_file(st->path);
    if (!text) return false;
    Passage* ps = NULL;
    int count = 0;
    bool ok = parse_text(st, text, &ps, &count);
    free(text);
    if (!ok) {
        fprintf(stderr, "[Opxium Story] Keeping the story as it was until the mistake is fixed\n");
        return false;
    }
    char screenName[160];
    snprintf(screenName, sizeof(screenName), "%s", st->passages[st->screen].name);
    clear_screen(st);   // choices point into the old passages
    free_passages(st->passages, st->passageCount);
    st->passages = ps;
    st->passageCount = count;
    int index = find_passage(ps, count, screenName);
    vars_copy(&st->vars, &st->snapshot);
    show_again(st, index >= 0 ? index : 0);
    printf("[Opxium Story] Reloaded %s\n", st->name);
    return true;
}

void opx_story_save(const OPXStory* st, OPXSave* save, const char* prefix) {
    if (!st || !save) return;
    char key[160];
    const char* pre = prefix ? prefix : "story.";
    snprintf(key, sizeof(key), "%spassage", pre);
    opx_save_set_string(save, key, st->passages[st->screen].name);
    // The numbers as they were when the passage on screen was reached, so loading shows it again
    size_t length = 1;
    for (int i = 0; i < st->snapshot.count; i++) length += strlen(st->snapshot.items[i].name) + 1;
    char* names = malloc(length);
    double* values = malloc(sizeof(double) * (size_t)(st->snapshot.count ? st->snapshot.count : 1));
    if (names && values) {
        names[0] = '\0';
        for (int i = 0; i < st->snapshot.count; i++) {
            if (i) strcat(names, "\n");
            strcat(names, st->snapshot.items[i].name);
            values[i] = st->snapshot.items[i].value;
        }
        snprintf(key, sizeof(key), "%snames", pre);
        opx_save_set_string(save, key, names);
        snprintf(key, sizeof(key), "%svalues", pre);
        opx_save_set_numbers(save, key, values, st->snapshot.count);
    }
    free(names);
    free(values);
}

bool opx_story_load_save(OPXStory* st, const OPXSave* save, const char* prefix) {
    if (!st || !save) return false;
    char key[160];
    const char* pre = prefix ? prefix : "story.";
    snprintf(key, sizeof(key), "%spassage", pre);
    int index = find_passage(st->passages, st->passageCount, opx_save_string(save, key, ""));
    if (index < 0) return false;
    snprintf(key, sizeof(key), "%snames", pre);
    const char* names = opx_save_string(save, key, "");
    int count = 1;
    for (const char* c = names; *c; c++) count += *c == '\n';
    double* values = malloc(sizeof(double) * (size_t)count);
    if (!values) return false;
    snprintf(key, sizeof(key), "%svalues", pre);
    int got = opx_save_numbers(save, key, values, count);
    vars_clear(&st->vars);
    const char* p = names;
    for (int i = 0; i < got && *p; i++) {
        const char* end = strchr(p, '\n');
        if (!end) end = p + strlen(p);
        char* name = copy_range(p, end);
        if (name) vars_set(&st->vars, name, values[i]);
        free(name);
        p = *end ? end + 1 : end;
    }
    free(values);
    st->hasCheck = false;
    show_again(st, index);
    return true;
}
