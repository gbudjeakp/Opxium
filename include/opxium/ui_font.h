#ifndef OPXIUM_UI_FONT_H
#define OPXIUM_UI_FONT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Letters for the UI. Text is UTF-8. Every letter is drawn the first time it is needed, at the size
// it is needed, into one picture that the UI renderer keeps on the GPU. So any letter a font has can
// be used, and none costs anything until then.
//
// Accents that are letters of their own (U+0301 and the like, as in the Urhobo "ẹ́") stand on the
// letter before. Hebrew and Arabic come out right too, see richtext.h. Scripts whose letters change
// places (Hindi, Thai vowels) do not.
//
// Games add fonts with opx_assets_font (assets.h). Font 0 is the engine's.

#define OPX_FONTS_MAX      8
#define OPX_FONT_SIZE_MAX  160   // pixels; bigger text is scaled up

typedef struct {
    uint32_t code;
    uint16_t font, size;         // pixels
    uint16_t x, y, w, h;         // where it is in the picture; w = 0 for a space
    float    left, top;          // from the pen on the baseline to the corner of the picture, in pixels
    float    advance;            // how far the pen moves, as a part of the font size
    bool     used;
} OPXGlyph;

typedef struct {
    unsigned char* data;         // the TTF or OTF file
    void*          info;
    float          unit;         // font units to a part of the font size
    float          ascent;       // from the top of a line to the baseline, as a part of the font size
} OPXFont;

typedef struct {
    OPXFont   fonts[OPX_FONTS_MAX];
    int       count;

    uint8_t*  pixels;            // the picture: atlasSize * atlasSize, how much of each pixel is covered
    int       atlasSize;
    int       penX, penY, rowHeight;
    int       dirtyTop, dirtyBottom;   // rows that changed since they were last uploaded
    bool      full;              // starts again at the next opx_fonts_frame

    OPXGlyph* glyphs;            // a hash table
    uint32_t  glyphCap, glyphCount;
} OPXFonts;

bool opx_fonts_init(OPXFonts* fonts, int atlasSize);
void opx_fonts_destroy(OPXFonts* fonts);

// Takes over `data` (from malloc), also when it fails. Returns the number of the font, or -1 if the
// data is not a font or there are OPX_FONTS_MAX already.
int opx_fonts_add(OPXFonts* fonts, unsigned char* data, size_t size);

// Once a frame, before any text. Throws the letters away if the picture was full.
void opx_fonts_frame(OPXFonts* fonts);

// The letter, drawn now if it has to be. Looks in the other fonts if this one does not have it; if
// none has, it is a '?'. NULL if there is no room left in this frame.
const OPXGlyph* opx_fonts_glyph(OPXFonts* fonts, int font, uint32_t code, int pixelSize);

// Width of a text with `spacing` after each letter
float opx_fonts_width(const OPXFonts* fonts, int font, const char* text, int length, float fontSize, float spacing);

// Reads one letter and moves `at` past it. Broken UTF-8 gives U+FFFD and moves one byte.
uint32_t opx_utf8_next(const char** at, const char* end);

#endif // OPXIUM_UI_FONT_H
