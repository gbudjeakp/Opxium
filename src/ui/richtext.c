#include "opxium/richtext.h"
#include "opxium/clay_ui.h"
#include "opxium/access.h"
#include "widgets_internal.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_PIECES 8192
#define MAX_BLOCKS 512
#define MAX_ICONS  128
#define LINE       1.25f
#define DEEPEST    16

enum { MOVE_NONE, MOVE_SHAKE, MOVE_WAVE };

typedef struct {
    Clay_Color color;
    uint16_t   size, font;
    uint8_t    move;
} Style;

// A word, a picture or a key, at its place in the text
typedef struct {
    float       x, y, w, space;     // `space`: the room after it
    Style       style;
    const char* text;
    int         length, letters, before;   // letters: with its spaces. before: how many come first
    const OPXUIPicture* picture;
    bool        key, round, glued;  // glued: no space before it, so no new line either
} Piece;

typedef struct { int first, count, shown; } Block;

static struct {
    Piece pieces[MAX_PIECES];
    int   count;
    Block blocks[MAX_BLOCKS];
    int   blockCount;
    struct { char name[32]; OPXUIPicture picture; } icons[MAX_ICONS];
    int   iconCount;
} R;

void opx_richtext_frame(void) { R.count = R.blockCount = 0; }

void opx_ui_icon(const char* name, OPXUIPicture picture) {
    int i = 0;
    while (i < R.iconCount && strcmp(R.icons[i].name, name) != 0) i++;
    if (i == MAX_ICONS) { fprintf(stderr, "[Opxium UI] No room for icon %s: there are %d\n", name, MAX_ICONS); return; }
    if (i == R.iconCount) R.iconCount++;
    snprintf(R.icons[i].name, sizeof(R.icons[i].name), "%s", name);
    R.icons[i].picture = picture;
}

static const OPXUIPicture* find_icon(const char* name) {
    for (int i = 0; i < R.iconCount; i++) if (strcmp(R.icons[i].name, name) == 0) return &R.icons[i].picture;
    return NULL;
}

// ── Reading ───────────────────────────────────────────────────────────────────

typedef enum { TAG_NONE, TAG_STYLE, TAG_BACK, TAG_ICON, TAG_KEY, TAG_WAIT } TagKind;

// What the [ at `p` begins. `style` is changed by a TAG_STYLE, `name` gets what is after the colon.
static TagKind read_tag(const char* p, const char** after, Style* style, char name[48]) {
    const char* close = p[1] == '[' ? NULL : strchr(p, ']');
    if (!close || close - p > 46) return TAG_NONE;
    char tag[48];
    snprintf(tag, sizeof(tag), "%.*s", (int)(close - p - 1), p + 1);
    *after = close + 1;
    const OPXUITheme* t = opx_ui_theme();
    if (strcmp(tag, "/") == 0) return TAG_BACK;
    const struct { const char* name; Clay_Color color; } COLORS[] = {
        {"accent", t->accent}, {"danger", t->danger}, {"success", t->success}, {"warning", t->warning}, {"muted", t->textMuted}};
    for (size_t i = 0; i < sizeof(COLORS) / sizeof(COLORS[0]); i++)
        if (strcmp(tag, COLORS[i].name) == 0) { style->color = COLORS[i].color; return TAG_STYLE; }
    if (tag[0] == '#' && strlen(tag) == 7) {
        char* end;
        const unsigned long rgb = strtoul(tag + 1, &end, 16);
        if (*end) return TAG_NONE;
        style->color = OPX_UI_HEX(rgb);
        return TAG_STYLE;
    }
    if (strcmp(tag, "big") == 0)   { style->size = (uint16_t)(style->size * 1.35f); return TAG_STYLE; }
    if (strcmp(tag, "small") == 0) { style->size = (uint16_t)(t->smallSize * opx_access()->textScale + 0.5f); return TAG_STYLE; }
    if (strcmp(tag, "title") == 0) { style->size = (uint16_t)(t->titleSize * opx_access()->textScale + 0.5f); style->font = t->titleFont; return TAG_STYLE; }
    if (strcmp(tag, "shake") == 0) { style->move = MOVE_SHAKE; return TAG_STYLE; }
    if (strcmp(tag, "wave") == 0)  { style->move = MOVE_WAVE; return TAG_STYLE; }
    const char* colon = strchr(tag, ':');
    if (!colon) return TAG_NONE;
    snprintf(name, 48, "%s", colon + 1);
    if (strncmp(tag, "icon:", 5) == 0) return TAG_ICON;
    if (strncmp(tag, "key:", 4) == 0)  return TAG_KEY;
    if (strncmp(tag, "wait:", 5) == 0) return TAG_WAIT;
    return TAG_NONE;
}

static float measure(const Style* s, const char* text, int length) {
    return opx_fonts_width(&opx_widgets_ui()->renderer->fonts, s->font, text, length, s->size, 0);
}

static Piece* add(const Style* s, bool glued, int* letters) {
    static Piece lost;
    Piece* p = R.count < MAX_PIECES ? &R.pieces[R.count++] : &lost;
    *p = (Piece){.style = *s, .glued = glued, .letters = 1, .before = *letters};
    *letters += 1;
    return p;
}

static void add_picture(Piece* p, const OPXUIPicture* picture) {
    int w = 1, h = 1;
    if (picture->src.w > 0 && picture->src.h > 0) { w = (int)picture->src.w; h = (int)picture->src.h; }
    else if (opx_widgets_ui()->renderer->sprites) opx_texture_size(opx_widgets_ui()->renderer->sprites, picture->texture, &w, &h);
    p->picture = picture;
    p->w = p->style.size * 1.2f * (float)w / (float)(h > 0 ? h : 1);
}

static void add_key(Piece* p, const char* action) {
    char binding[32], shown[32];
    opx_input_hint(opx_widgets_input(), action, binding, sizeof(binding), shown, sizeof(shown));
    const OPXUIPicture* picture = find_icon(binding);
    if (picture) { add_picture(p, picture); return; }
    const Clay_String s = opx_widgets_store(shown, (int)strlen(shown));
    p->text   = s.chars;
    p->length = s.length;
    p->key    = true;
    p->round  = strncmp(binding, "Gamepad:", 8) == 0 && strlen(shown) == 1;
    p->w      = p->round ? p->style.size * 1.2f : fmaxf(measure(&p->style, s.chars, s.length) + p->style.size * 0.7f, p->style.size * 1.2f);
}

// Cuts the text in pieces, and puts a piece with length -1 where a new line was asked for
static void read_pieces(const char* text, int* letters) {
    const OPXUITheme* t = opx_ui_theme();
    const float scale = opx_access()->textScale;
    Style stack[DEEPEST], now = {t->text, (uint16_t)(t->textSize * scale + 0.5f), t->font, MOVE_NONE};
    int depth = 0;
    bool glued = false;
    for (const char* p = text; *p;) {
        char name[48];
        const char* after = p;
        Style next = now;
        const TagKind tag = *p == '[' ? read_tag(p, &after, &next, name) : TAG_NONE;
        if (tag != TAG_NONE) {
            p = after;
            if (tag == TAG_STYLE) {
                if (depth < DEEPEST) stack[depth++] = now;
                now = next;
            } else if (tag == TAG_BACK) {
                if (depth > 0) now = stack[--depth];
            } else if (tag != TAG_WAIT) {
                Piece* piece = add(&now, glued, letters);
                const OPXUIPicture* picture = tag == TAG_ICON ? find_icon(name) : NULL;
                if (picture) add_picture(piece, picture);
                else if (tag == TAG_KEY) add_key(piece, name);
                glued = true;
            }
        } else if (*p == '\n') {
            add(&now, false, letters)->length = -1;
            glued = false;
            p++;
        } else if (*p == ' ') {
            const float space = measure(&now, " ", 1);
            if (R.count > 0 && *letters > 0) { R.pieces[R.count - 1].space += space; R.pieces[R.count - 1].letters++; }
            *letters += 1;
            glued = false;
            p++;
        } else {
            const char* from = p;
            int n = 0;
            if (p[0] == '[' && p[1] == '[') { from = p + 1; p += 2; n = 1; }   // [[ is one
            const char* end = text + strlen(text);
            while (*p && *p != ' ' && *p != '\n' && (*p != '[' || p == from)) { opx_utf8_next(&p, end); n++; }
            Piece* piece = add(&now, glued, letters);
            piece->text    = from;
            piece->length  = (int)(p - from);
            piece->letters = n;
            *letters += n - 1;
            piece->w = measure(&now, from, piece->length);
            glued = true;
        }
    }
}

// ── Lines ─────────────────────────────────────────────────────────────────────

static void swap_order(Piece* p, int from, int to) {
    for (to--; from < to; from++, to--) { const Piece x = p[from]; p[from] = p[to]; p[to] = x; }
}

static bool goes_right(const Piece* p) { return p->text && p->length > 0 && opx_text_is_rtl(p->text, p->length); }

// Gives the pieces of one line their places. Returns how high the line is.
static float place_line(Piece* p, int count, float y, float width, bool rightToLeft) {
    float tallest = 0, across = 0;
    for (int i = 0; i < count; i++) {
        tallest = fmaxf(tallest, p[i].style.size);
        across += p[i].w + (i + 1 < count ? p[i].space : 0);
    }
    if (rightToLeft) {   // the words from right to left, but what is not Hebrew or Arabic among itself as it was
        for (int i = 0; i < count; i++) {
            int end = i;
            while (end < count && !goes_right(&p[end])) end++;
            if (end > i + 1) swap_order(p, i, end);
            if (end > i) i = end - 1;
        }
        swap_order(p, 0, count);
    }
    float x = rightToLeft ? width - across : 0;
    for (int i = 0; i < count; i++) {
        if (rightToLeft && i > 0) x += p[i].space;
        p[i].x = x;
        p[i].y = y + (tallest - p[i].style.size) * 0.8f;   // on one baseline
        x += p[i].w + (rightToLeft ? 0 : p[i].space);
    }
    return tallest * LINE;
}

static Clay_Dimensions place(Piece* p, int count, float most, bool rightToLeft) {
    float widest = 0, x = 0;
    int ends[1024], lines = 0, word = 0;
    for (int i = 0; i < count; i++) {
        if (!p[i].glued) word = i;
        const bool asked = p[i].length == -1;
        const int from = lines ? ends[lines - 1] : 0;
        if ((asked || (x + p[i].w > most && word > from)) && lines < 1023) {
            ends[lines++] = asked ? i + 1 : word;
            if (asked) { x = 0; word = i + 1; continue; }
            x = 0;
            for (int k = word; k < i; k++) x += p[k].w + p[k].space;
        }
        widest = fmaxf(widest, x + p[i].w);
        x += p[i].w + p[i].space;
    }
    ends[lines++] = count;
    float y = 0;
    for (int l = 0; l < lines; l++) {
        const int from = l ? ends[l - 1] : 0;
        if (ends[l] > from) y += place_line(p + from, ends[l] - from, y, widest, rightToLeft);
    }
    return (Clay_Dimensions){ceilf(widest), ceilf(y)};
}

// ── Drawing ───────────────────────────────────────────────────────────────────

static void draw_text(OPXUIRenderer* r, const Piece* p, float x, float y, int letters) {
    const float color[4] = {p->style.color.r, p->style.color.g, p->style.color.b, p->style.color.a};
    const float size = p->style.size;
    int length = p->length;
    if (letters < p->letters) {
        const char* at = p->text;
        for (int i = 0; i < letters && at < p->text + p->length; i++) opx_utf8_next(&at, p->text + p->length);
        length = (int)(at - p->text);
    }
    y += size * (LINE - 1) * 0.5f;
    const float strength = opx_ui_motion();
    if (p->style.move == MOVE_NONE || strength <= 0 || opx_text_is_rtl(p->text, p->length)) {
        opx_uirender_text_font(r, p->style.font, x, y, size, 0, p->text, length, color);
        return;
    }
    const float time = opx_widgets_time();
    int i = p->before;
    for (const char* at = p->text, *end = at + length; at < end; i++) {
        const char* from = at;
        opx_utf8_next(&at, end);
        float dx = 0, dy = 0;
        if (p->style.move == MOVE_WAVE) dy = sinf(time * 6 + (float)i * 0.6f) * size * 0.12f;
        else {   // another place twenty times a second
            const uint32_t h = ((uint32_t)(time * 20) * 2654435761u) ^ ((uint32_t)i * 40503u * 2246822519u);
            dx = ((float)((h >> 8) & 255) / 255 - 0.5f) * size * 0.14f;
            dy = ((float)((h >> 17) & 255) / 255 - 0.5f) * size * 0.14f;
        }
        opx_uirender_text_font(r, p->style.font, x + dx * strength, y + dy * strength, size, 0, from, (int)(at - from), color);
        x += opx_fonts_width(&r->fonts, p->style.font, from, (int)(at - from), size, 0);
    }
}

static void draw_block(OPXUIRenderer* r, OPXRect box, const void* data) {
    const Block* b = data;
    for (int i = b->first; i < b->first + b->count; i++) {
        const Piece* p = &R.pieces[i];
        const int letters = b->shown - p->before;
        if (letters <= 0) continue;
        const float x = box.x + p->x, y = box.y + p->y, size = p->style.size;
        if (p->picture) {
            opx_uirender_picture(r, p->picture, (OPXRect){x, y + size * 0.025f, p->w, size * 1.2f}, NULL, NULL);
        } else if (p->key) {
            const OPXUITheme* t = opx_ui_theme();
            const OPXRect cap = {x, y + size * 0.025f, p->w, size * 1.2f};
            const float round = p->round ? size : size * 0.25f, radii[4] = {round, round, round, round}, widths[4] = {1, 1, 1, p->round ? 1 : 2};
            opx_uirender_box(r, cap, radii, (float[4]){t->control.r, t->control.g, t->control.b, 255});
            opx_uirender_border(r, cap, radii, widths, (float[4]){t->textMuted.r, t->textMuted.g, t->textMuted.b, 255});
            const float small = size * 0.85f, w = opx_fonts_width(&r->fonts, p->style.font, p->text, p->length, small, 0);
            opx_uirender_text_font(r, p->style.font, x + (p->w - w) * 0.5f, cap.y + (cap.h - small) * 0.5f - 0.5f, small, 0, p->text, p->length,
                                   (float[4]){t->text.r, t->text.g, t->text.b, 255});
        } else if (p->length > 0) {
            draw_text(r, p, x, y, letters);
        }
    }
}

static void show(const char* text, int letters) {
    float most = opx_widgets_take_width();
    OPXClayUI* ui = opx_widgets_ui();
    if (!ui || R.blockCount == MAX_BLOCKS) return;
    const float margin = opx_ui_theme()->margin;
    // All the room there is: known from the frame before
    Clay__OpenElement();
    const uint32_t id = Clay_GetOpenElementId();
    const bool fill = most < 0;
    if (fill) {
        const Clay_ElementData last = Clay_GetElementData((Clay_ElementId){.id = id});
        most = last.found && last.boundingBox.width > 1 ? last.boundingBox.width : 320;
    } else if (most == 0) most = opx_widgets_screen() - margin * 4;
    const bool right = opx_ui_theme()->rightToLeft || opx_text_is_rtl(text, (int)strlen(text));
    const Clay_String kept = opx_widgets_store(text, (int)strlen(text));
    Block* b = &R.blocks[R.blockCount++];
    b->first = R.count;
    int total = 0;
    read_pieces(kept.chars, &total);
    b->count = R.count - b->first;
    b->shown = letters < 0 ? total + 1 : letters;
    const Clay_Dimensions d = place(&R.pieces[b->first], b->count, most, right);
    Clay__ConfigureOpenElement((Clay_ElementDeclaration){
        .layout = {.sizing = {fill ? CLAY_SIZING_GROW(0) : CLAY_SIZING_FIXED(d.width), CLAY_SIZING_FIXED(d.height)}},
        .custom = {.customData = opx_ui_custom(ui, draw_block, b)},
    });
    Clay__CloseElement();
}

void opx_ui_rich(const char* format, ...) {
    char text[2048];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    show(text, -1);
}

void opx_ui_rich_typed(const OPXTypewriter* t, const char* text) { show(text, t->done ? -1 : (int)t->shown); }

// ── Typewriter ────────────────────────────────────────────────────────────────

static uint32_t hash_of(const char* s) {
    uint32_t h = 2166136261u;
    for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
    return h ? h : 1;
}

// The letter with this number, or 0 past the end; *wait gets the seconds of a [wait:] just before it
static uint32_t letter_at(const char* text, int index, float* wait) {
    const char* end = text + strlen(text);
    int n = 0;
    *wait = 0;
    for (const char* p = text; *p;) {
        char name[48];
        const char* after = p;
        Style unused = {.size = 10};
        const TagKind tag = *p == '[' ? read_tag(p, &after, &unused, name) : TAG_NONE;
        if (tag != TAG_NONE) {
            p = after;
            if (tag == TAG_WAIT && n == index) *wait += fmaxf((float)atof(name), 0);
            if (tag == TAG_ICON || tag == TAG_KEY) { if (n == index) return 0xFFFC; n++; }
            continue;
        }
        if (p[0] == '[' && p[1] == '[') p++;
        const uint32_t c = opx_utf8_next(&p, end);
        if (n++ == index) return c;
    }
    return 0;
}

bool opx_typewriter(OPXTypewriter* t, const char* text, float dt) {
    const uint32_t id = hash_of(text);
    if (t->text != id) { t->text = id; t->shown = t->hold = 0; t->done = false; }
    const float speed = t->speed > 0 ? t->speed : 40;
    bool heard = false;
    while (!t->done && dt > 0) {
        if (t->hold > 0) {
            const float held = fminf(t->hold, dt);
            t->hold -= held;
            dt -= held;
            continue;
        }
        const int before = (int)t->shown;
        const float need = (float)(before + 1) - t->shown;
        if (dt * speed < need) { t->shown += dt * speed; break; }
        dt -= need / speed;
        t->shown = (float)(before + 1);
        float wait, unused;
        const uint32_t c = letter_at(text, before, &unused), next = letter_at(text, before + 1, &wait);
        if (c > ' ') heard = true;
        if (!next) t->done = true;
        t->hold = wait;
        if (next == ' ' || next == '\n') t->hold += c == '.' || c == '!' || c == '?' ? 8 / speed : c == ',' ? 4 / speed : 0;
    }
    return heard;
}

void opx_typewriter_finish(OPXTypewriter* t) { t->done = true; }

// ── Messages ──────────────────────────────────────────────────────────────────

void opx_log(OPXLog* log, const char* format, ...) {
    const int at = (log->first + log->count) % OPX_LOG_LINES;
    if (log->count < OPX_LOG_LINES) log->count++;
    else log->first = (log->first + 1) % OPX_LOG_LINES;
    va_list args;
    va_start(args, format);
    vsnprintf(log->lines[at], OPX_LOG_TEXT, format, args);
    va_end(args);
}

void opx_ui_log(OPXLog* log, float width, float height) {
    const Clay_ElementId id = Clay_GetElementIdWithIndex(CLAY_STRING("OpxiumLog"), (uint32_t)((uintptr_t)log >> 4));
    Clay__OpenElementWithId(id);
    const Clay_ScrollContainerData s = Clay_GetScrollContainerData(id);
    if (s.found && s.scrollPosition) {
        // Near the end as it was before the newest message made it longer: stay there
        const float end = fminf(s.scrollContainerDimensions.height - s.contentDimensions.height, 0);
        if (s.scrollPosition->y <= log->end + 24) s.scrollPosition->y = end;
        log->end = end;
    }
    Clay__ConfigureOpenElement((Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_FIXED(width), CLAY_SIZING_FIXED(height)}, .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = 2},
        .clip = {.vertical = true, .childOffset = Clay_GetScrollOffset()},
    });
    for (int i = 0; i < log->count; i++) {
        opx_ui_width(width);
        opx_ui_rich("%s", log->lines[(log->first + i) % OPX_LOG_LINES]);
    }
    Clay__CloseElement();
}
