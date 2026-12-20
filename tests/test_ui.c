// Unit tests for the UI: letters, clipping and what is sent to the GPU (no GPU or window needed)
#include "opxium/clay_ui.h"
#include <clay.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static unsigned char* read_font(size_t* size) {
    FILE* f = fopen("resources/fonts/default.ttf", "rb");
    if (!f) { fprintf(stderr, "Run the tests from the engine folder\n"); exit(1); }
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    rewind(f);
    unsigned char* data = malloc(*size);
    if (fread(data, 1, *size, f) != *size) exit(1);
    fclose(f);
    return data;
}

static void add_default(OPXFonts* fonts) {
    size_t size;
    unsigned char* data = read_font(&size);
    CHECK(opx_fonts_add(fonts, data, size) == 0);
}

static uint32_t first(const char* text, int length, int* used) {
    const char* at = text;
    uint32_t code = opx_utf8_next(&at, text + length);
    *used = (int)(at - text);
    return code;
}

static void test_utf8(void) {
    int n;
    CHECK(first("a", 1, &n) == 'a' && n == 1);
    CHECK(first("\xC3\xA9", 2, &n) == 0xE9 && n == 2);             // é
    CHECK(first("\xE1\xBB\x8D", 3, &n) == 0x1ECD && n == 3);       // ọ
    CHECK(first("\xF0\x9F\x94\xA5", 4, &n) == 0x1F525 && n == 4);
    // Broken: cut short, a lone second byte, too long a way to write '/', half a pair, too big
    CHECK(first("\xC3", 1, &n) == 0xFFFD && n == 1);
    CHECK(first("\xE1\xBB", 2, &n) == 0xFFFD && n == 1);
    CHECK(first("\xA9", 1, &n) == 0xFFFD && n == 1);
    CHECK(first("\xC0\xAF", 2, &n) == 0xFFFD && n == 1);
    CHECK(first("\xE0\x80\xAF", 3, &n) == 0xFFFD && n == 1);
    CHECK(first("\xED\xA0\x80", 3, &n) == 0xFFFD && n == 1);
    CHECK(first("\xF4\x90\x80\x80", 4, &n) == 0xFFFD && n == 1);
}

static void test_fonts(void) {
    OPXFonts f;
    CHECK(opx_fonts_init(&f, 512));
    CHECK(opx_fonts_glyph(&f, 0, 'A', 20) == NULL && opx_fonts_width(&f, 0, "A", 1, 20, 0) == 0);   // no font yet
    CHECK(opx_fonts_add(&f, calloc(1, 64), 64) == -1 && opx_fonts_add(&f, NULL, 0) == -1);
    add_default(&f);

    OPXGlyph a = *opx_fonts_glyph(&f, 0, 'A', 20);
    CHECK(a.w > 5 && a.h > 5 && a.top < 0 && a.advance > 0.3f);
    CHECK(opx_fonts_glyph(&f, 0, ' ', 20)->w == 0 && opx_fonts_glyph(&f, 0, ' ', 20)->advance > 0);
    uint32_t count = f.glyphCount;
    CHECK(opx_fonts_glyph(&f, 0, 'A', 20)->x == a.x && f.glyphCount == count);       // kept
    CHECK(opx_fonts_glyph(&f, 0, 'A', 40)->h > a.h && f.glyphCount == count + 1);    // another size is another picture
    CHECK(opx_fonts_glyph(&f, 7, 'A', 20)->x == a.x);                                // no such font: the first
    OPXGlyph unknown = *opx_fonts_glyph(&f, 0, 0x3042, 20), question = *opx_fonts_glyph(&f, 0, '?', 20);
    CHECK(unknown.w == question.w && unknown.advance == question.advance);
    CHECK(opx_fonts_glyph(&f, 0, 0x1ECD, 20)->advance != question.advance);           // ọ is in the font

    // Width counts letters, not bytes, and the space after each
    float e = opx_fonts_width(&f, 0, "e", 1, 100, 0);
    CHECK(fabsf(opx_fonts_width(&f, 0, "\xC3\xA9\xC3\xA9", 4, 100, 3) - 2 * (opx_fonts_width(&f, 0, "\xC3\xA9", 2, 100, 0) + 3)) < 0.01f);
    CHECK(e > 30 && e < 80);

    // No two letters share a pixel, also after the table has grown
    for (uint32_t c = 0x21; c < 0x250; c++) opx_fonts_glyph(&f, 0, c, 14);
    static uint8_t owner[512][512];
    memset(owner, 0, sizeof(owner));
    bool apart = true;
    for (uint32_t i = 0; i < f.glyphCap; i++) {
        const OPXGlyph* g = &f.glyphs[i];
        for (int y = 0; g->used && y < g->h; y++)
            for (int x = 0; x < g->w; x++) { if (owner[g->y + y][g->x + x]) apart = false; owner[g->y + y][g->x + x] = 1; }
    }
    CHECK(apart && f.glyphCount > 400);

    // Full: says so, and starts again with the next frame
    const OPXGlyph* g = &a;
    for (uint32_t c = 0x21; c < 0x250 && g; c++) g = opx_fonts_glyph(&f, 0, c, 60);
    CHECK(g == NULL && f.full);
    opx_fonts_frame(&f);
    CHECK(!f.full && f.glyphCount == 0 && opx_fonts_glyph(&f, 0, 'A', 60) != NULL);
    CHECK(f.dirtyTop == 0 && f.dirtyBottom == 512);
    opx_fonts_destroy(&f);
}

// A renderer that fills ordinary memory, and one texture of 10 x 10
static OPXUIRenderer ui;
static OPXSpriteRenderer sprites;

static void start_renderer(void) {
    memset(&ui, 0, sizeof(ui));
    CHECK(opx_fonts_init(&ui.fonts, 1024));
    add_default(&ui.fonts);
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) ui.mapped[i] = malloc(sizeof(OPXUIVertex) * OPX_UI_MAX_VERTICES);
    sprites.textures[3] = (OPXTexture){.used = true, .width = 10, .height = 10};
    ui.sprites = &sprites;
}

static const float RED[4] = {255, 0, 0, 255};

static void test_batches(void) {
    opx_uirender_begin(&ui, 0, 800, 600, 2);
    opx_uirender_rect(&ui, 10, 10, 50, 50, 255, 0, 0, 255);
    opx_uirender_text(&ui, 10, 10, 16, "Hi", 2, 255, 255, 255, 255);
    CHECK(ui.batchCount == 1 && ui.vertexCount == 18);   // boxes and letters go together
    OPXUIPicture p = {.texture = {3}};
    opx_uirender_picture(&ui, &p, (OPXRect){0, 0, 100, 100}, NULL, NULL);
    opx_uirender_rect(&ui, 0, 0, 5, 5, 0, 0, 0, 255);    // and with pictures
    CHECK(ui.batchCount == 2 && ui.batches[1].texture == 3 && ui.batches[1].count == 12 && ui.batches[1].first == 18);

    opx_uirender_picture(&ui, &(OPXUIPicture){.texture = {9}}, (OPXRect){0, 0, 9, 9}, NULL, NULL);   // no such texture
    CHECK(ui.vertexCount == 30);

    // Edges of 3 pixels, twice as big, around a middle that stretches
    uint32_t at = ui.vertexCount;
    p.slice = 3;
    p.scale = 2;
    opx_uirender_picture(&ui, &p, (OPXRect){100, 100, 60, 40}, NULL, NULL);
    CHECK(ui.vertexCount == at + 9 * 6);
    const OPXUIVertex* v = &ui.mapped[0][at];
    CHECK(v[2].pos[0] == 106 && v[2].pos[1] == 106 && fabsf(v[2].uv[0] - 0.3f) < 1e-5f);
    const OPXUIVertex* mid = v + 4 * 6;
    CHECK(mid[2].pos[0] == 154 && mid[2].pos[1] == 134 && fabsf(mid[2].uv[0] - 0.7f) < 1e-5f);

    at = ui.vertexCount;
    opx_uirender_picture(&ui, &(OPXUIPicture){.texture = {3}, .src = {0, 0, 5, 5}, .flipX = true}, (OPXRect){0, 0, 10, 10}, NULL, NULL);
    v = &ui.mapped[0][at];
    CHECK(fabsf(v[0].uv[0] - 0.5f) < 1e-5f && fabsf(v[1].uv[0]) < 1e-5f);

    at = ui.vertexCount;
    opx_uirender_picture(&ui, &(OPXUIPicture){.texture = {3}, .tint = {255, 0, 0, 51}}, (OPXRect){0, 0, 9, 9}, NULL, NULL);
    v = &ui.mapped[0][at];
    CHECK(v->color[0] == 1 && v->color[1] == 0 && fabsf(v->color[3] - 0.2f) < 1e-5f);

    // Corners never reach past the middle
    at = ui.vertexCount;
    opx_uirender_box(&ui, (OPXRect){0, 0, 40, 20}, (float[4]){99, 4, 0, -1}, RED);
    v = &ui.mapped[0][at];
    CHECK(v->radii[0] == 10 && v->radii[1] == 4 && v->radii[2] == 0 && v->radii[3] == 0);

    for (int i = 0; i < OPX_UI_MAX_VERTICES; i++) opx_uirender_rect(&ui, 0, 0, 1, 1, 0, 0, 0, 255);
    CHECK(ui.vertexCount <= OPX_UI_MAX_VERTICES);
}

static void test_clips(void) {
    opx_uirender_begin(&ui, 1, 800, 600, 1);
    opx_uirender_clip_push(&ui, (OPXRect){100, 100, 200, 200});
    opx_uirender_clip_push(&ui, (OPXRect){50, 250, 100, 100});
    opx_uirender_rect(&ui, 0, 0, 800, 600, 0, 0, 0, 255);
    OPXRect c = ui.batches[0].clip;
    CHECK(c.x == 100 && c.y == 250 && c.w == 50 && c.h == 50);   // what is in both
    opx_uirender_clip_push(&ui, (OPXRect){600, 0, 10, 10});
    opx_uirender_rect(&ui, 0, 0, 800, 600, 0, 0, 0, 255);
    CHECK(ui.vertexCount == 6);                                  // nothing is in all three
    for (int i = 0; i < 3; i++) opx_uirender_clip_pop(&ui);
    opx_uirender_rect(&ui, 0, 0, 800, 600, 0, 0, 0, 255);
    CHECK(ui.batchCount == 2 && ui.batches[1].clip.w == 800);

    for (int i = 0; i < 40; i++) opx_uirender_clip_push(&ui, (OPXRect){0, 0, 400, 400});   // too many, but they match
    for (int i = 0; i < 40; i++) opx_uirender_clip_pop(&ui);
    opx_uirender_clip_pop(&ui);                                                             // one too many
    opx_uirender_rect(&ui, 0, 0, 1, 1, 0, 0, 0, 255);
    CHECK(ui.batches[ui.batchCount - 1].clip.w == 800);
}

static OPXClayUI clay;

static void list_frame(const OPXUIInput* input) {
    opx_uirender_begin(&ui, 0, 400, 300, 1);
    opx_clay_ui_begin(&clay, input, 400, 300, 1.0f / 60);
    CLAY(CLAY_ID("List"), {.layout = {.sizing = {CLAY_SIZING_FIXED(200), CLAY_SIZING_FIXED(100)}, .layoutDirection = CLAY_TOP_TO_BOTTOM},
                           .clip = {.vertical = true, .childOffset = Clay_GetScrollOffset()}}) {
        for (int i = 0; i < 10; i++)
            CLAY(CLAY_IDI("Row", (uint32_t)i), {.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(30)}},
                                                .image = {opx_ui_picture(&clay, (OPXUIPicture){.texture = {3}})},
                                                .cornerRadius = CLAY_CORNER_RADIUS(6)}) {}
    }
    opx_clay_ui_end(&clay, 1.0f / 60);
}

static void test_scrolling(void) {
    CHECK(opx_clay_ui_init(&clay, &ui, 400, 300));
    OPXUIInput input = {.mouseX = 50, .mouseY = 50};
    list_frame(&input);
    list_frame(&input);
    CHECK(ui.batchCount == 1 && ui.batches[0].texture == 3 && ui.batches[0].clip.w == 200 && ui.batches[0].clip.h == 100);
    CHECK(ui.mapped[0][0].radii[0] == 6 && ui.mapped[0][0].color[0] == 1);   // no tint is white
    float top = ui.mapped[0][0].pos[1];
    input.scroll = -1;
    list_frame(&input);
    CHECK(ui.mapped[0][0].pos[1] == top - 30);
    for (int i = 0; i < 30; i++) {
        list_frame(&input);
        Clay_ScrollContainerData d = Clay_GetScrollContainerData(CLAY_ID("List"));
        CHECK(d.found && d.scrollPosition->y >= -200);                       // never past the end, not for one frame
    }
    input.mouseX = 300;                                                      // not over the list
    input.scroll = 5;
    float before = Clay_GetScrollContainerData(CLAY_ID("List")).scrollPosition->y;
    list_frame(&input);
    CHECK(before == -200 && Clay_GetScrollContainerData(CLAY_ID("List")).scrollPosition->y == before);

    for (int i = 0; i < OPX_UI_MAX_PICTURES + 10; i++) CHECK(opx_ui_picture(&clay, (OPXUIPicture){.texture = {3}}) != NULL);
    opx_clay_ui_destroy(&clay);
}

int main(void) {
    test_utf8();
    test_fonts();
    start_renderer();
    test_batches();
    test_clips();
    test_scrolling();
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) free(ui.mapped[i]);
    opx_fonts_destroy(&ui.fonts);
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
