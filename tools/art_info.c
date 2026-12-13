// Says what is in a picture or animation and writes a copy with every frame numbered:
//     make art FILE=assets/tilesets/tiles.png CELL=18x18
// The numbers are the ones .tile in a level's legend and opx_art_clip use.

#include "opxium/art.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// 3x5 digits, one row per three bits
static const unsigned short DIGITS[10] = {
    075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717,
};

typedef struct { unsigned char* rgba; int w, h; } Canvas;

static void fill(Canvas* c, int x, int y, int w, int h, int r, int g, int b) {
    for (int py = y; py < y + h; py++)
        for (int px = x; px < x + w; px++) {
            if (px < 0 || py < 0 || px >= c->w || py >= c->h) continue;
            unsigned char* p = c->rgba + ((size_t)py * (size_t)c->w + (size_t)px) * 4;
            p[0] = (unsigned char)r; p[1] = (unsigned char)g; p[2] = (unsigned char)b; p[3] = 255;
        }
}

static void number(Canvas* c, int value, int x, int y, int dot) {
    char text[16];
    snprintf(text, sizeof(text), "%d", value);
    for (const char* d = text; *d; d++, x += 4 * dot)
        for (int i = 0; i < 15; i++)
            if (DIGITS[*d - '0'] >> (14 - i) & 1) fill(c, x + i % 3 * dot, y + i / 3 * dot, dot, dot, 255, 255, 255);
}

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "Usage: %s <picture or folder> <out.png> [WxH]\n", argv[0]); return 1; }
    OPXArtCut cut = {0};
    if (argc > 3 && sscanf(argv[3], "%dx%d", &cut.cellW, &cut.cellH) != 2) {
        fprintf(stderr, "CELL must look like 16x16, not '%s'\n", argv[3]);
        return 1;
    }
    OPXArt art;
    if (!opx_art_load(&art, argv[1], cut)) return 1;
    opx_art_print(&art);

    // Big enough to read: frames are shown at a whole multiple of their size, at least 48 pixels wide
    int scale = 1;
    while (art.frameW * scale < 48 && scale < 16) scale++;
    const int dot = 2, label = 5 * dot + 4, cellW = art.frameW * scale + 6, cellH = art.frameH * scale + label + 6;
    int columns = art.sheet.columns;
    if (columns * cellW > 1600) columns = 1600 / cellW > 0 ? 1600 / cellW : 1;
    const int rows = (art.frameCount + columns - 1) / columns;
    Canvas out = {NULL, columns * cellW, rows * cellH};
    if ((double)out.w * out.h > 2e8) { printf("Too many frames to draw them all\n"); return 0; }
    out.rgba = malloc((size_t)out.w * (size_t)out.h * 4);
    if (!out.rgba) return 1;
    fill(&out, 0, 0, out.w, out.h, 36, 38, 46);

    for (int i = 0; i < art.frameCount; i++) {
        const OPXRect src = opx_sheet_frame(&art.sheet, i);
        const int x0 = i % columns * cellW + 3, y0 = i / columns * cellH + 3;
        number(&out, i, x0, y0, dot);
        for (int y = 0; y < art.frameH; y++) {
            for (int x = 0; x < art.frameW; x++) {
                const unsigned char* p = art.pixels + ((size_t)((int)src.y + y) * (size_t)art.sheetW + (size_t)((int)src.x + x)) * 4;
                const int under = (x + y) % 2 ? 64 : 76;   // a chequerboard shows what is see-through
                int mixed[3];
                for (int k = 0; k < 3; k++) mixed[k] = (p[k] * p[3] + under * (255 - p[3])) / 255;
                fill(&out, x0 + x * scale, y0 + label + y * scale, scale, scale, mixed[0], mixed[1], mixed[2]);
            }
        }
    }
    bool ok = stbi_write_png(argv[2], out.w, out.h, 4, out.rgba, out.w * 4) != 0;
    if (ok) printf("Numbered frames: %s\n", argv[2]);
    else fprintf(stderr, "Cannot write %s\n", argv[2]);
    free(out.rgba);
    opx_art_free(&art);
    return ok ? 0 : 1;
}
