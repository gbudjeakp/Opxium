#include "opxium/stats.h"
#include "opxium/save.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_name(char* out, size_t capacity, const char* name) {
    snprintf(out, capacity, "%s", name ? name : "");
}

static OPXStat* find(const OPXStats* s, const char* name) {
    if (!s || !name) return NULL;
    for (int i = 0; i < s->count; i++)
        if (strcmp(s->stats[i].name, name) == 0) return &s->stats[i];
    return NULL;
}

static OPXStat* find_or_make(OPXStats* s, const char* name) {
    OPXStat* st = find(s, name);
    if (st || !name || !*name) return st;
    if (s->count == s->capacity) {
        int bigger = s->capacity ? s->capacity * 2 : 16;
        OPXStat* grown = realloc(s->stats, sizeof(OPXStat) * (size_t)bigger);
        if (!grown) return NULL;
        s->stats = grown;
        s->capacity = bigger;
    }
    st = &s->stats[s->count++];
    memset(st, 0, sizeof(*st));
    copy_name(st->name, sizeof(st->name), name);
    return st;
}

void opx_stats_free(OPXStats* s) {
    if (!s) return;
    free(s->stats);
    free(s->modifiers);
    memset(s, 0, sizeof(*s));
}

// Every modifier of one stat, summed
static void sum_modifiers(const OPXStats* s, const char* name, double* add, double* pct) {
    *add = *pct = 0;
    for (int i = 0; i < s->modifierCount; i++)
        if (strcmp(s->modifiers[i].stat, name) == 0) {
            *add += s->modifiers[i].add;
            *pct += s->modifiers[i].percent;
        }
}

static double value_of(const OPXStats* s, const OPXStat* st, int depth) {
    double add, pct;
    sum_modifiers(s, st->name, &add, &pct);
    double v = (st->base + add) * (1.0 + pct / 100.0);
    if (!st->limited) return v;
    double top = st->max;
    if (st->maxStat[0]) {
        const OPXStat* other = find(s, st->maxStat);
        top = other && other != st && depth < 4 ? value_of(s, other, depth + 1) : INFINITY;
    }
    if (v > top) v = top;
    if (v < st->min) v = st->min;
    return v;
}

void opx_stat_set(OPXStats* s, const char* name, double base) {
    OPXStat* st = find_or_make(s, name);
    if (st) st->base = base;
}

double opx_stat_base(const OPXStats* s, const char* name) {
    const OPXStat* st = find(s, name);
    return st ? st->base : 0.0;
}

double opx_stat(const OPXStats* s, const char* name) {
    const OPXStat* st = find(s, name);
    return st ? value_of(s, st, 0) : 0.0;
}

bool opx_stat_has(const OPXStats* s, const char* name) { return find(s, name) != NULL; }

double opx_stat_change(OPXStats* s, const char* name, double amount) {
    OPXStat* st = find_or_make(s, name);
    if (!st) return 0.0;
    st->base += amount;
    // The base itself is kept inside the limits, so healing past the top is not banked
    if (st->limited) {
        double add, pct;
        sum_modifiers(s, name, &add, &pct);
        double scale = 1.0 + pct / 100.0, kept = value_of(s, st, 0);
        if (scale != 0.0 && (st->base + add) * scale != kept) st->base = kept / scale - add;
    }
    return value_of(s, st, 0);
}

void opx_stat_limit(OPXStats* s, const char* name, double min, double max) {
    OPXStat* st = find_or_make(s, name);
    if (!st) return;
    st->limited = true;
    st->min = min;
    st->max = max;
    st->maxStat[0] = '\0';
}

void opx_stat_limit_by(OPXStats* s, const char* name, double min, const char* maxStat) {
    OPXStat* st = find_or_make(s, name);
    if (!st) return;
    st->limited = true;
    st->min = min;
    st->max = INFINITY;
    copy_name(st->maxStat, sizeof(st->maxStat), maxStat);
}

void opx_stat_modify(OPXStats* s, const char* stat, const char* source, double add, double percent) {
    if (!s || !stat) return;
    find_or_make(s, stat);
    if (s->modifierCount == s->modifierCapacity) {
        int bigger = s->modifierCapacity ? s->modifierCapacity * 2 : 16;
        OPXStatModifier* grown = realloc(s->modifiers, sizeof(OPXStatModifier) * (size_t)bigger);
        if (!grown) return;
        s->modifiers = grown;
        s->modifierCapacity = bigger;
    }
    OPXStatModifier* m = &s->modifiers[s->modifierCount++];
    copy_name(m->stat, sizeof(m->stat), stat);
    copy_name(m->source, sizeof(m->source), source);
    m->add = add;
    m->percent = percent;
}

int opx_stat_unmodify(OPXStats* s, const char* source) {
    if (!s || !source) return 0;
    int kept = 0, removed = 0;
    for (int i = 0; i < s->modifierCount; i++) {
        if (strcmp(s->modifiers[i].source, source) == 0) { removed++; continue; }
        s->modifiers[kept++] = s->modifiers[i];
    }
    s->modifierCount = kept;
    return removed;
}

bool opx_stat_modified_by(const OPXStats* s, const char* source) {
    if (!s || !source) return false;
    for (int i = 0; i < s->modifierCount; i++)
        if (strcmp(s->modifiers[i].source, source) == 0) return true;
    return false;
}

int opx_stats_count(const OPXStats* s) { return s ? s->count : 0; }

const char* opx_stats_name(const OPXStats* s, int index) {
    return s && index >= 0 && index < s->count ? s->stats[index].name : NULL;
}

void opx_stats_save(const OPXStats* s, OPXSave* save, const char* prefix) {
    if (!s || !save) return;
    char key[128];
    for (int i = 0; i < s->count; i++) {
        snprintf(key, sizeof(key), "%s%s", prefix ? prefix : "", s->stats[i].name);
        opx_save_set_number(save, key, s->stats[i].base);
    }
}

void opx_stats_load(OPXStats* s, const OPXSave* save, const char* prefix) {
    if (!s || !save) return;
    char key[128];
    for (int i = 0; i < s->count; i++) {
        snprintf(key, sizeof(key), "%s%s", prefix ? prefix : "", s->stats[i].name);
        s->stats[i].base = opx_save_number(save, key, s->stats[i].base);
    }
}

// ── Experience and levels ─────────────────────────────────────────────────────

OPXXp    opx_xp_make(double firstLevelXp, double growth) {
    OPXXp l = {0};
    l.level  = 1;
    l.first  = firstLevelXp > 0 ? firstLevelXp : 100;
    l.growth = growth > 0 ? growth : 1.5;
    return l;
}

double opx_xp_needed(const OPXXp* l) {
    return l->first * pow(l->growth, l->level - 1);
}

int opx_xp_add(OPXXp* l, double xp) {
    int gained = 0;
    if (xp <= 0) return 0;
    l->xp += xp;
    while (l->xp >= opx_xp_needed(l)) {
        if (l->maxLevel > 0 && l->level >= l->maxLevel) {
            l->xp = opx_xp_needed(l);   // full at the top
            break;
        }
        l->xp -= opx_xp_needed(l);
        l->level++;
        gained++;
    }
    return gained;
}

double opx_xp_progress(const OPXXp* l) {
    double need = opx_xp_needed(l);
    return need > 0 ? fmin(l->xp / need, 1.0) : 0.0;
}

// ── Checks ────────────────────────────────────────────────────────────────────

float opx_check_chance(double skill, double difficulty) {
    double c = 0.5 + (skill - difficulty) * 0.05;
    if (c < 0.05) c = 0.05;
    if (c > 0.95) c = 0.95;
    return (float)c;
}

OPXCheck opx_check_odds(OPXRandom* rng, float chance) {
    OPXCheck c = {0};
    c.chance   = chance;
    c.roll     = opx_random_unit(rng ? rng : opx_rand_shared());
    c.success  = c.roll < chance;
    c.critical = c.roll < chance * 0.1f;
    return c;
}

OPXCheck opx_check(OPXRandom* rng, double skill, double difficulty) {
    return opx_check_odds(rng, opx_check_chance(skill, difficulty));
}
