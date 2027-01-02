#include "opxium/richtext.h"
#include "opxium/ui_font.h"
#include "text_order.h"
#include <string.h>

// ── What kind of letter ───────────────────────────────────────────────────────

typedef enum { LEFT, RIGHT, NUMBER, NEUTRAL, MARK } Kind;

bool opx_text_is_mark(uint32_t c) {
    return (c >= 0x0300 && c <= 0x036F) || (c >= 0x0591 && c <= 0x05BD) || c == 0x05BF || (c >= 0x05C1 && c <= 0x05C7 && c != 0x05C3 && c != 0x05C6) ||
           (c >= 0x064B && c <= 0x065F) || c == 0x0670 || (c >= 0x06D6 && c <= 0x06DC) || (c >= 0x1AB0 && c <= 0x1AFF) || (c >= 0x1DC0 && c <= 0x1DFF);
}

static Kind kind_of(uint32_t c) {
    if (opx_text_is_mark(c)) return MARK;
    if ((c >= '0' && c <= '9') || (c >= 0x0660 && c <= 0x0669) || (c >= 0x06F0 && c <= 0x06F9)) return NUMBER;
    if ((c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF)) return RIGHT;
    if (c < 0x80) return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ? LEFT : NEUTRAL;
    if ((c >= 0x80 && c < 0xC0) || (c >= 0x2000 && c < 0x2070) || (c >= 0x20A0 && c < 0x20D0) || (c >= 0x2190 && c < 0x2C00) || (c >= 0x3000 && c < 0x3005))
        return NEUTRAL;
    return LEFT;
}

static bool any_right(const char* text, int length) {
    for (int i = 0; i < length; i++) {   // U+0590 on begins with byte D6; most text has none that high
        const unsigned char b = (unsigned char)text[i];
        if ((b >= 0xD6 && b <= 0xDF) || b == 0xE0 || b == 0xEF) return true;
    }
    return false;
}

bool opx_text_is_rtl(const char* text, int length) {
    if (!any_right(text, length)) return false;
    for (const char* p = text, *end = text + length; p < end;) {
        const Kind k = kind_of(opx_utf8_next(&p, end));
        if (k == LEFT || k == RIGHT) return k == RIGHT;
    }
    return false;
}

// ── Arabic: the shape depends on the neighbours ───────────────────────────────
// The fonts have the shapes as letters of their own, in the order alone, end, start, middle. `forms`
// 2 is for letters that join only to the one before them.

typedef struct { uint16_t code, shape; uint8_t forms; } Joined;

static const Joined JOINED[] = {
    {0x0621, 0xFE80, 1}, {0x0622, 0xFE81, 2}, {0x0623, 0xFE83, 2}, {0x0624, 0xFE85, 2}, {0x0625, 0xFE87, 2}, {0x0626, 0xFE89, 4},
    {0x0627, 0xFE8D, 2}, {0x0628, 0xFE8F, 4}, {0x0629, 0xFE93, 2}, {0x062A, 0xFE95, 4}, {0x062B, 0xFE99, 4}, {0x062C, 0xFE9D, 4},
    {0x062D, 0xFEA1, 4}, {0x062E, 0xFEA5, 4}, {0x062F, 0xFEA9, 2}, {0x0630, 0xFEAB, 2}, {0x0631, 0xFEAD, 2}, {0x0632, 0xFEAF, 2},
    {0x0633, 0xFEB1, 4}, {0x0634, 0xFEB5, 4}, {0x0635, 0xFEB9, 4}, {0x0636, 0xFEBD, 4}, {0x0637, 0xFEC1, 4}, {0x0638, 0xFEC5, 4},
    {0x0639, 0xFEC9, 4}, {0x063A, 0xFECD, 4}, {0x0641, 0xFED1, 4}, {0x0642, 0xFED5, 4}, {0x0643, 0xFED9, 4}, {0x0644, 0xFEDD, 4},
    {0x0645, 0xFEE1, 4}, {0x0646, 0xFEE5, 4}, {0x0647, 0xFEE9, 4}, {0x0648, 0xFEED, 2}, {0x0649, 0xFEEF, 2}, {0x064A, 0xFEF1, 4},
    {0x067E, 0xFB56, 4}, {0x0686, 0xFB7A, 4}, {0x0698, 0xFB8A, 2}, {0x06A9, 0xFB8E, 4}, {0x06AF, 0xFB92, 4}, {0x06CC, 0xFBFC, 4},
};

static const Joined* joined(uint32_t c) {
    for (size_t i = 0; i < sizeof(JOINED) / sizeof(JOINED[0]); i++) if (JOINED[i].code == c) return &JOINED[i];
    return NULL;
}

uint32_t opx_text_unshaped(uint32_t c) {
    if (c < 0xFB50) return 0;
    for (size_t i = 0; i < sizeof(JOINED) / sizeof(JOINED[0]); i++)
        if (c >= JOINED[i].shape && c < (uint32_t)JOINED[i].shape + JOINED[i].forms) return JOINED[i].code;
    return 0;
}

static int beside(const uint32_t* c, int count, int i, int way) {   // the next letter that way, past the marks
    for (i += way; i >= 0 && i < count; i += way) if (!opx_text_is_mark(c[i])) return i;
    return -1;
}

static bool joins_on(uint32_t c) {   // to the letter after it
    const Joined* j = joined(c);
    return c == 0x0640 || (j && j->forms == 4);
}

static bool joins_back(uint32_t c) {
    const Joined* j = joined(c);
    return c == 0x0640 || (j && j->forms >= 2);
}

static int shape(uint32_t* c, int count) {
    uint32_t out[OPX_TEXT_LINE_MAX];
    int n = 0;
    for (int i = 0; i < count; i++) {
        const Joined* j = joined(c[i]);
        if (!j) { out[n++] = c[i]; continue; }
        const int before = beside(c, count, i, -1), after = beside(c, count, i, 1);
        const bool back = j->forms >= 2 && before >= 0 && joins_on(c[before]);
        // Lam and alef together are one letter
        if (c[i] == 0x0644 && i + 1 < count) {
            static const uint16_t ALEF[4][2] = {{0x0622, 0xFEF5}, {0x0623, 0xFEF7}, {0x0625, 0xFEF9}, {0x0627, 0xFEFB}};
            int a = 0;
            while (a < 4 && c[i + 1] != ALEF[a][0]) a++;
            if (a < 4) { out[n++] = ALEF[a][1] + back; i++; continue; }
        }
        const bool on = j->forms == 4 && after >= 0 && joins_back(c[after]);
        out[n++] = j->shape + (on ? (back ? 3u : 2u) : (back ? 1u : 0u));
    }
    memcpy(c, out, sizeof(uint32_t) * (size_t)n);
    return n;
}

// ── The order ─────────────────────────────────────────────────────────────────
// The usual rules for mixed text, without the signs that put one inside the other

static uint32_t mirrored(uint32_t c) {
    static const char PAIRS[] = "()[]{}<>";
    const char* at = c < 0x80 && c ? strchr(PAIRS, (int)c) : NULL;
    if (at) return (uint32_t)PAIRS[(at - PAIRS) ^ 1];
    return c == 0xAB ? 0xBB : c == 0xBB ? 0xAB : c;
}

static void turn(uint32_t* c, uint8_t* level, int from, int to) {
    for (to--; from < to; from++, to--) {
        const uint32_t x = c[from]; c[from] = c[to]; c[to] = x;
        const uint8_t  y = level[from]; level[from] = level[to]; level[to] = y;
    }
}

int opx_text_visual(const char* text, int length, uint32_t* out, int most) {
    uint32_t c[OPX_TEXT_LINE_MAX];
    int n = 0;
    for (const char* p = text, *end = text + length; p < end && n < OPX_TEXT_LINE_MAX && n < most;) c[n++] = opx_utf8_next(&p, end);
    if (any_right(text, length)) {
        n = shape(c, n);
        uint8_t kind[OPX_TEXT_LINE_MAX], level[OPX_TEXT_LINE_MAX];
        const Kind base = opx_text_is_rtl(text, length) ? RIGHT : LEFT;
        Kind strong = base;
        for (int i = 0; i < n; i++) {
            kind[i] = (uint8_t)kind_of(c[i]);
            if (kind[i] == LEFT || kind[i] == RIGHT) strong = (Kind)kind[i];
            else if (kind[i] == NUMBER && strong == LEFT) kind[i] = LEFT;
            else if (kind[i] == MARK) kind[i] = i > 0 ? kind[i - 1] : NEUTRAL;
        }
        for (int i = 0; i < n; i++) {
            if (kind[i] != NEUTRAL) continue;
            int end = i;
            while (end < n && kind[end] == NEUTRAL) end++;
            const Kind a = i > 0 ? (kind[i - 1] == LEFT ? LEFT : RIGHT) : base, b = end < n ? (kind[end] == LEFT ? LEFT : RIGHT) : base;
            // A dot or a colon inside a number belongs to it
            const bool inside = end == i + 1 && i > 0 && end < n && kind[i - 1] == NUMBER && kind[end] == NUMBER && (c[i] == '.' || c[i] == ',' || c[i] == ':');
            for (; i < end; i++) kind[i] = (uint8_t)(inside ? NUMBER : a == b ? a : base);
            i--;
        }
        for (int i = 0; i < n; i++) {
            level[i] = kind[i] == RIGHT ? 1 : kind[i] == NUMBER ? 2 : base == RIGHT ? 2 : 0;
            if (level[i] == 1) c[i] = mirrored(c[i]);
        }
        for (uint8_t l = 2; l > 0; l--)
            for (int i = 0; i < n; i++) {
                if (level[i] < l) continue;
                int end = i;
                while (end < n && level[end] >= l) end++;
                turn(c, level, i, end);
                i = end;
            }
        // A mark is kept after its letter, where it is drawn over it
        for (int i = 0; i < n; i++) {
            int end = i;
            while (end < n && opx_text_is_mark(c[end])) end++;
            if (end == i || end == n || kind_of(c[end]) != RIGHT) { i = end > i ? end - 1 : i; continue; }
            const uint32_t letter = c[end];
            memmove(c + i + 1, c + i, sizeof(uint32_t) * (size_t)(end - i));
            c[i] = letter;
            i = end;
        }
    }
    memcpy(out, c, sizeof(uint32_t) * (size_t)n);
    return n;
}

bool opx_text_needs_order(const char* text, int length) { return any_right(text, length); }
