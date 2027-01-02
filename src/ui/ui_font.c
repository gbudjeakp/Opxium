#define STB_TRUETYPE_IMPLEMENTATION
#include "../../vendor/stb_truetype.h"

#include "opxium/ui_font.h"
#include "opxium/richtext.h"
#include "text_order.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GLYPHS_START 512   // a power of two, as every size of the table

uint32_t opx_utf8_next(const char** at, const char* end) {
    const unsigned char* p = (const unsigned char*)*at;
    size_t left = (size_t)(end - *at);
    uint32_t code = p[0], least;
    int more;
    (*at)++;
    if (code < 0x80) return code;
    if (code >= 0xC2 && code < 0xE0)      { more = 1; code &= 0x1F; least = 0x80; }
    else if (code >= 0xE0 && code < 0xF0) { more = 2; code &= 0x0F; least = 0x800; }
    else if (code >= 0xF0 && code < 0xF5) { more = 3; code &= 0x07; least = 0x10000; }
    else return 0xFFFD;
    if (left < (size_t)more + 1) return 0xFFFD;
    for (int i = 1; i <= more; i++) {
        if ((p[i] & 0xC0) != 0x80) return 0xFFFD;
        code = code << 6 | (p[i] & 0x3F);
    }
    if (code < least || code > 0x10FFFF || (code >= 0xD800 && code < 0xE000)) return 0xFFFD;
    *at += more;
    return code;
}

// ── Fonts ─────────────────────────────────────────────────────────────────────

bool opx_fonts_init(OPXFonts* fonts, int atlasSize) {
    memset(fonts, 0, sizeof(*fonts));
    fonts->atlasSize   = atlasSize;
    fonts->pixels      = calloc((size_t)atlasSize, (size_t)atlasSize);
    fonts->glyphs      = calloc(GLYPHS_START, sizeof(OPXGlyph));
    fonts->glyphCap    = GLYPHS_START;
    fonts->penX        = fonts->penY = 1;
    fonts->dirtyBottom = atlasSize;   // all of it has to reach the GPU once
    if (fonts->pixels && fonts->glyphs) return true;
    opx_fonts_destroy(fonts);
    return false;
}

void opx_fonts_destroy(OPXFonts* fonts) {
    for (int i = 0; i < fonts->count; i++) {
        free(fonts->fonts[i].data);
        free(fonts->fonts[i].info);
    }
    free(fonts->pixels);
    free(fonts->glyphs);
    memset(fonts, 0, sizeof(*fonts));
}

int opx_fonts_add(OPXFonts* fonts, unsigned char* data, size_t size) {
    stbtt_fontinfo* info = malloc(sizeof(stbtt_fontinfo));
    int offset = data && size > 12 ? stbtt_GetFontOffsetForIndex(data, 0) : -1;
    if (!info || fonts->count == OPX_FONTS_MAX || offset < 0 || !stbtt_InitFont(info, data, offset)) {
        free(info);
        free(data);
        return -1;
    }
    int ascent, descent, gap;
    stbtt_GetFontVMetrics(info, &ascent, &descent, &gap);
    if (ascent <= descent) { free(info); free(data); return -1; }
    OPXFont* f = &fonts->fonts[fonts->count];
    *f = (OPXFont){.data = data, .info = info, .unit = 1.0f / (float)(ascent - descent),
                   .ascent = (float)ascent / (float)(ascent - descent)};
    return fonts->count++;
}

// Which font has this letter, and which of its pictures it is
static int find_shape(const OPXFonts* fonts, int* font, uint32_t code) {
    if (*font < 0 || *font >= fonts->count) *font = 0;
    for (int pass = 0; pass < 3; pass++) {
        for (int i = 0; i <= fonts->count; i++) {   // the one asked for, then all of them
            int f = i == 0 ? *font : i - 1;
            int shape = stbtt_FindGlyphIndex(fonts->fonts[f].info, (int)code);
            if (shape) { *font = f; return shape; }
        }
        // A font without the joined shapes of Arabic may have the plain letters
        const uint32_t plain = opx_text_unshaped(code);
        code = plain && pass == 0 ? plain : '?';
    }
    return 0;
}

static float shape_advance(const OPXFont* f, int shape) {
    int advance, left;
    stbtt_GetGlyphHMetrics(f->info, shape, &advance, &left);
    return (float)advance * f->unit;
}

// ── The picture ───────────────────────────────────────────────────────────────

static OPXGlyph* find_slot(OPXGlyph* table, uint32_t cap, uint32_t code, int font, int size) {
    uint32_t h = (code * 2654435761u) ^ ((uint32_t)size * 40503u) ^ ((uint32_t)font * 7919u);
    for (uint32_t i = h ^ h >> 15;; i++) {
        OPXGlyph* g = &table[i & (cap - 1)];
        if (!g->used || (g->code == code && g->font == font && g->size == size)) return g;
    }
}

static bool grow(OPXFonts* fonts) {
    uint32_t cap = fonts->glyphCap * 2;
    OPXGlyph* table = calloc(cap, sizeof(OPXGlyph));
    if (!table) return false;
    for (uint32_t i = 0; i < fonts->glyphCap; i++) {
        const OPXGlyph* g = &fonts->glyphs[i];
        if (g->used) *find_slot(table, cap, g->code, g->font, g->size) = *g;
    }
    free(fonts->glyphs);
    fonts->glyphs   = table;
    fonts->glyphCap = cap;
    return true;
}

void opx_fonts_frame(OPXFonts* fonts) {
    if (!fonts->full) return;
    memset(fonts->glyphs, 0, fonts->glyphCap * sizeof(OPXGlyph));
    memset(fonts->pixels, 0, (size_t)fonts->atlasSize * (size_t)fonts->atlasSize);
    fonts->glyphCount  = 0;
    fonts->penX        = fonts->penY = 1;
    fonts->rowHeight   = 0;
    fonts->dirtyTop    = 0;
    fonts->dirtyBottom = fonts->atlasSize;
    fonts->full        = false;
}

const OPXGlyph* opx_fonts_glyph(OPXFonts* fonts, int font, uint32_t code, int pixelSize) {
    if (fonts->count == 0) return NULL;
    if (font < 0 || font >= fonts->count) font = 0;
    if (pixelSize < 1) pixelSize = 1;
    if (pixelSize > OPX_FONT_SIZE_MAX) pixelSize = OPX_FONT_SIZE_MAX;
    OPXGlyph* g = find_slot(fonts->glyphs, fonts->glyphCap, code, font, pixelSize);
    if (g->used) return g;
    if (fonts->glyphCount * 2 >= fonts->glyphCap) {
        if (!grow(fonts)) return NULL;
        g = find_slot(fonts->glyphs, fonts->glyphCap, code, font, pixelSize);
    }

    int from = font, shape = find_shape(fonts, &from, code);
    const OPXFont* f = &fonts->fonts[from];
    float scale = f->unit * (float)pixelSize;
    int x0, y0, x1, y1;
    stbtt_GetGlyphBitmapBox(f->info, shape, scale, scale, &x0, &y0, &x1, &y1);
    int w = x1 - x0, h = y1 - y0;
    OPXGlyph made = {.code = code, .font = (uint16_t)font, .size = (uint16_t)pixelSize, .advance = shape_advance(f, shape),
                     .left = (float)x0, .top = (float)y0, .used = true};
    if (w > 0 && h > 0) {
        const int size = fonts->atlasSize;
        if (fonts->penX + w + 1 > size) {   // a new row, with a pixel between the letters
            fonts->penX = 1;
            fonts->penY += fonts->rowHeight + 1;
            fonts->rowHeight = 0;
        }
        if (w + 2 > size || fonts->penY + h + 1 > size) {
            fonts->full = true;
            return NULL;
        }
        stbtt_MakeGlyphBitmap(f->info, fonts->pixels + fonts->penY * size + fonts->penX, w, h, size, scale, scale, shape);
        made.x = (uint16_t)fonts->penX;
        made.y = (uint16_t)fonts->penY;
        made.w = (uint16_t)w;
        made.h = (uint16_t)h;
        if (fonts->dirtyBottom <= fonts->dirtyTop) { fonts->dirtyTop = made.y; fonts->dirtyBottom = made.y + h; }
        if (made.y < fonts->dirtyTop) fonts->dirtyTop = made.y;
        if (made.y + h > fonts->dirtyBottom) fonts->dirtyBottom = made.y + h;
        fonts->penX += w + 1;
        if (h > fonts->rowHeight) fonts->rowHeight = h;
    }
    *g = made;
    fonts->glyphCount++;
    return g;
}

float opx_fonts_width(const OPXFonts* fonts, int font, const char* text, int length, float fontSize, float spacing) {
    if (fonts->count == 0) return 0;
    float width = 0;
    const char* end = text + length;
    if (opx_text_needs_order(text, length)) {
        uint32_t codes[OPX_TEXT_LINE_MAX];
        const int count = opx_text_visual(text, length, codes, OPX_TEXT_LINE_MAX);
        for (int i = 0; i < count; i++) {
            if (opx_text_is_mark(codes[i])) continue;
            int from = font, shape = find_shape(fonts, &from, codes[i]);
            width += shape_advance(&fonts->fonts[from], shape) * fontSize + spacing;
        }
        return width;
    }
    while (text < end) {
        const uint32_t code = opx_utf8_next(&text, end);
        if (opx_text_is_mark(code)) continue;   // it stands on the letter before
        int from = font, shape = find_shape(fonts, &from, code);
        width += shape_advance(&fonts->fonts[from], shape) * fontSize + spacing;
    }
    return width;
}
