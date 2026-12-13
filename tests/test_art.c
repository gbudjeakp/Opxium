// Unit tests for reading pictures and animations and playing their clips (no GPU needed)
#include "opxium/opxium.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

#define DIR "build/test_art"
static const OPXArtCut AUTO = {0, 0, 0};

static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

// Every frame of the test pictures is one colour, so a frame can be told by its red channel
static int red(const OPXArt* art, int frame, int x, int y) {
    OPXRect r = opx_sheet_frame(&art->sheet, frame);
    const unsigned char* p = art->pixels + ((size_t)((int)r.y + y) * (size_t)art->sheetW + (size_t)((int)r.x + x)) * 4;
    return p[3] ? p[0] : -1;
}

// A row of `count` frames; frame i is filled with red = 10 * (i + 1)
static void write_strip(const char* file, int count, int w, int h) {
    unsigned char* rgba = calloc((size_t)(count * w * h), 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < count * w; x++) {
            unsigned char* p = rgba + (y * count * w + x) * 4;
            p[0] = (unsigned char)(10 * (x / w + 1));
            p[3] = 255;
        }
    CHECK(stbi_write_png(file, count * w, h, 4, rgba, count * w * 4));
    free(rgba);
}

static void write_bytes(const char* file, const void* data, size_t size) {
    FILE* f = fopen(file, "wb");
    CHECK(f && fwrite(data, 1, size, f) == size);
    if (f) fclose(f);
}

static void test_png_names(void) {
    OPXArt art;
    write_strip(DIR "/plain.png", 4, 8, 8);
    CHECK(opx_art_load(&art, DIR "/plain.png", AUTO));
    CHECK(art.frameCount == 1 && art.frameW == 32 && art.frameH == 8);
    opx_art_free(&art);

    CHECK(opx_art_load(&art, DIR "/plain.png", (OPXArtCut){8, 8, 0}));   // told how to cut it
    CHECK(art.frameCount == 4 && art.frameW == 8 && red(&art, 2, 0, 0) == 30);
    opx_art_free(&art);

    write_strip(DIR "/run_strip4.png", 4, 6, 9);
    CHECK(opx_art_load(&art, DIR "/run_strip4.png", AUTO));
    CHECK(art.frameCount == 4 && art.frameW == 6 && art.frameH == 9 && red(&art, 3, 5, 8) == 40);
    opx_art_free(&art);

    write_strip(DIR "/tiles_8x4.png", 3, 8, 8);
    CHECK(opx_art_load(&art, DIR "/tiles_8x4.png", AUTO));
    CHECK(art.frameCount == 6 && red(&art, 1, 0, 0) == 20 && red(&art, 5, 7, 3) == 30);
    opx_art_free(&art);

    write_strip(DIR "/Jump (8x8).png", 2, 8, 8);
    CHECK(opx_art_load(&art, DIR "/Jump (8x8).png", AUTO));
    CHECK(art.frameCount == 2);
    opx_art_free(&art);

    CHECK(!opx_art_load(&art, DIR "/nothing.png", AUTO));
    CHECK(!opx_art_load(&art, DIR "/plain.png", (OPXArtCut){64, 64, 0}));
}

static void test_folder(void) {
    mkdir(DIR "/hero", 0755);
    write_strip(DIR "/hero/walk_1.png", 1, 8, 8);
    write_strip(DIR "/hero/walk_2.png", 1, 8, 4);    // shorter: stands on the same ground
    write_strip(DIR "/hero/walk_10.png", 1, 16, 8);  // wide, but a numbered file is one frame
    write_strip(DIR "/hero/Idle.png", 3, 8, 8);      // a strip of square frames
    write_bytes(DIR "/hero/notes.txt", "hello", 5);

    OPXArt art;
    CHECK(opx_art_load(&art, DIR "/hero", AUTO));
    CHECK(art.frameCount == 6 && art.frameW == 16 && art.frameH == 8);
    const OPXArtClip* walk = opx_art_find_clip(&art, "walk");
    const OPXArtClip* idle = opx_art_find_clip(&art, "idle");   // any case
    CHECK(walk && walk->count == 3 && idle && idle->count == 3);
    if (walk && idle) {
        CHECK(red(&art, idle->first + 1, 8, 4) == 20);
        CHECK(red(&art, walk->first + 1, 8, 3) == -1 && red(&art, walk->first + 1, 8, 4) == 10);
        CHECK(red(&art, walk->first + 2, 0, 0) == 10);          // walk_10 is last, not second
    }
    opx_art_free(&art);
}

static void test_sheet_json(void) {
    // Three 8x8 frames; the middle one was trimmed to 4x4 and goes back to where it was
    write_strip(DIR "/cat.png", 3, 8, 8);
    const char* json =
        "{\"frames\":{"
        "\"cat 0.aseprite\":{\"frame\":{\"x\":0,\"y\":0,\"w\":8,\"h\":8},\"duration\":50},"
        "\"cat 1.aseprite\":{\"frame\":{\"x\":8,\"y\":0,\"w\":4,\"h\":4},\"trimmed\":true,"
        "\"spriteSourceSize\":{\"x\":2,\"y\":3,\"w\":4,\"h\":4},\"sourceSize\":{\"w\":8,\"h\":8},\"duration\":200},"
        "\"cat 2.aseprite\":{\"frame\":{\"x\":16,\"y\":0,\"w\":8,\"h\":8},\"duration\":50}},"
        "\"meta\":{\"image\":\"C:\\\\art\\\\cat.png\",\"frameTags\":["
        "{\"name\":\"sit\",\"from\":0,\"to\":0,\"direction\":\"forward\"},"
        "{\"name\":\"purr\",\"from\":1,\"to\":2,\"direction\":\"pingpong\",\"repeat\":\"1\"}]}}";
    write_bytes(DIR "/cat.json", json, strlen(json));

    const char* files[2] = {DIR "/cat.png", DIR "/cat.json"};   // either name finds both
    for (int i = 0; i < 2; i++) {
        OPXArt art;
        CHECK(opx_art_load(&art, files[i], AUTO));
        CHECK(art.frameCount == 3 && art.frameW == 8);
        CHECK(near(art.durations[1], 0.2f));
        CHECK(red(&art, 1, 1, 3) == -1 && red(&art, 1, 2, 3) == 20 && red(&art, 1, 6, 3) == -1);
        const OPXArtClip* purr = opx_art_find_clip(&art, "purr");
        CHECK(purr && purr->first == 1 && purr->count == 2 && purr->direction == OPX_ART_PINGPONG && purr->once);
        opx_art_free(&art);
    }

    // TexturePacker's list form, without tags: the names give the clips
    json = "{\"frames\":["
           "{\"filename\":\"walk_0.png\",\"frame\":{\"x\":0,\"y\":0,\"w\":8,\"h\":8}},"
           "{\"filename\":\"walk_1.png\",\"frame\":{\"x\":8,\"y\":0,\"w\":8,\"h\":8}},"
           "{\"filename\":\"hurt_0.png\",\"frame\":{\"x\":16,\"y\":0,\"w\":8,\"h\":8}}],"
           "\"meta\":{\"image\":\"cat.png\"}}";
    write_bytes(DIR "/packed.json", json, strlen(json));
    OPXArt art;
    CHECK(opx_art_load(&art, DIR "/packed.json", AUTO));
    const OPXArtClip* walk = opx_art_find_clip(&art, "walk");
    const OPXArtClip* hurt = opx_art_find_clip(&art, "hurt");
    CHECK(walk && walk->first == 0 && walk->count == 2 && hurt && hurt->first == 2 && hurt->count == 1);
    opx_art_free(&art);

    write_bytes(DIR "/level.json", "{\"width\":3}", 11);
    CHECK(!opx_art_load(&art, DIR "/level.json", AUTO));
}

// ── Aseprite: builds a small file byte by byte ────────────────────────────────

typedef struct { unsigned char data[8192]; size_t size; } Bytes;
static void b8(Bytes* b, int v)  { b->data[b->size++] = (unsigned char)v; }
static void b16(Bytes* b, int v) { b8(b, v); b8(b, v >> 8); }
static void b32(Bytes* b, int v) { b16(b, v); b16(b, v >> 16); }
static void zeros(Bytes* b, int n) { while (n--) b8(b, 0); }
static void text(Bytes* b, const char* s) { b16(b, (int)strlen(s)); while (*s) b8(b, *s++); }
static void set32(Bytes* b, size_t at, size_t v) { for (int i = 0; i < 4; i++) b->data[at + (size_t)i] = (unsigned char)(v >> (8 * i)); }
static size_t chunk(Bytes* b, int type) { size_t at = b->size; b32(b, 0); b16(b, type); return at; }
static void end_chunk(Bytes* b, size_t at) { set32(b, at, b->size - at); }

static void layer(Bytes* b, int flags, int type, int depth, int opacity) {
    size_t c = chunk(b, 0x2004);
    b16(b, flags); b16(b, type); b16(b, depth); b32(b, 0); b16(b, 0); b8(b, opacity); zeros(b, 3); text(b, "layer");
    end_chunk(b, c);
}

// A w x h cel of one colour, raw or zlib-compressed
static void cel(Bytes* b, int layerIndex, int x, int y, int w, int h, int r, int a, bool compressed) {
    unsigned char pixels[256];
    for (int i = 0; i < w * h; i++) { pixels[i * 4] = (unsigned char)r; pixels[i * 4 + 1] = pixels[i * 4 + 2] = 0; pixels[i * 4 + 3] = (unsigned char)a; }
    size_t c = chunk(b, 0x2005);
    b16(b, layerIndex); b16(b, x); b16(b, y); b8(b, 255); b16(b, compressed ? 2 : 0); zeros(b, 7); b16(b, w); b16(b, h);
    int size = w * h * 4;
    unsigned char* data = compressed ? stbi_zlib_compress(pixels, size, &size, 8) : pixels;
    for (int i = 0; i < size; i++) b8(b, data[i]);
    if (compressed) free(data);
    end_chunk(b, c);
}

static size_t frame(Bytes* b, int chunks, int ms) {
    size_t at = b->size;
    b32(b, 0); b16(b, 0xF1FA); b16(b, chunks); b16(b, ms); b16(b, 0); b32(b, chunks);
    return at;
}

static void build_aseprite(Bytes* b) {
    b->size = 0;
    b32(b, 0); b16(b, 0xA5E0); b16(b, 2); b16(b, 4); b16(b, 4); b16(b, 32); b32(b, 1); b16(b, 100);
    zeros(b, 128 - (int)b->size);

    size_t f = frame(b, 8, 150);
    layer(b, 1, 0, 0, 255);          // 0: shown
    layer(b, 0, 1, 0, 255);          // 1: a hidden group...
    layer(b, 1, 0, 1, 255);          // 2: ...hides what is in it
    layer(b, 1, 0, 0, 255);          // 3: shown, on top
    size_t t = chunk(b, 0x2018);
    b16(b, 1); zeros(b, 8); b16(b, 0); b16(b, 1); b8(b, 1); b16(b, 0); zeros(b, 10); text(b, "spin");
    end_chunk(b, t);
    cel(b, 0, 0, 0, 4, 4, 100, 255, true);
    cel(b, 2, 0, 0, 4, 4, 200, 255, false);
    cel(b, 3, 3, -1, 2, 2, 50, 255, false);   // hangs over the corner
    set32(b, f, b->size - f);

    f = frame(b, 2, 0);
    size_t c = chunk(b, 0x2005);     // linked to the cel of frame 0
    b16(b, 0); b16(b, 1); b16(b, 0); b8(b, 255); b16(b, 1); zeros(b, 7); b16(b, 0);
    end_chunk(b, c);
    cel(b, 3, 2, 2, 1, 1, 200, 128, true);    // half see-through over red 100
    set32(b, f, b->size - f);
    set32(b, 0, b->size);
}

static void test_aseprite(void) {
    static Bytes b;
    build_aseprite(&b);
    write_bytes(DIR "/spin.aseprite", b.data, b.size);

    OPXArt art;
    CHECK(opx_art_load(&art, DIR "/spin.aseprite", AUTO));
    CHECK(art.frameCount == 2 && art.frameW == 4 && art.frameH == 4);
    CHECK(near(art.durations[0], 0.15f) && near(art.durations[1], 0.1f));   // 0 ms: the file's speed
    CHECK(red(&art, 0, 0, 0) == 100 && red(&art, 0, 3, 0) == 50 && red(&art, 0, 3, 1) == 100);
    CHECK(red(&art, 1, 0, 0) == -1 && red(&art, 1, 1, 0) == 100);           // the linked cel keeps its own place
    CHECK(abs(red(&art, 1, 2, 2) - 150) <= 1);
    const OPXArtClip* spin = opx_art_find_clip(&art, "spin");
    CHECK(spin && spin->first == 0 && spin->count == 2 && spin->direction == OPX_ART_REVERSE);
    opx_art_free(&art);

    // Cut short anywhere, it must say no and not read past the end
    int accepted = 0;
    for (size_t n = 0; n < b.size; n += 41) {
        write_bytes(DIR "/broken.ase", b.data, n);
        if (opx_art_load(&art, DIR "/broken.ase", AUTO)) { accepted++; opx_art_free(&art); }
    }
    CHECK(accepted == 0);
}

static void test_gif(void) {
    // 2x1 pixels, two frames: red for 0.2 s, then blue for 0.5 s
    static const unsigned char GIF[] = {
        'G','I','F','8','9','a', 2,0, 1,0, 0x80,0,0, 255,0,0, 0,0,255,
        0x21,0xF9,4, 4, 20,0, 0, 0, 0x2C, 0,0,0,0, 2,0,1,0, 0, 2, 2, 0x04,0x0A, 0,
        0x21,0xF9,4, 4, 50,0, 0, 0, 0x2C, 0,0,0,0, 2,0,1,0, 0, 2, 2, 0x4C,0x0A, 0, 0x3B};
    write_bytes(DIR "/blink.gif", GIF, sizeof(GIF));
    OPXArt art;
    CHECK(opx_art_load(&art, DIR "/blink.gif", AUTO));
    CHECK(art.frameCount == 2 && art.frameW == 2 && art.frameH == 1);
    CHECK(near(art.durations[0], 0.2f) && near(art.durations[1], 0.5f));
    CHECK(red(&art, 0, 0, 0) == 255 && red(&art, 1, 0, 0) == 0);
    opx_art_free(&art);
}

static void test_piskel(void) {
    // Two 2x2 frames side by side in one PNG
    write_strip(DIR "/piskel_source.png", 2, 2, 2);
    FILE* f = fopen(DIR "/piskel_source.png", "rb");
    unsigned char png[512];
    size_t size = f ? fread(png, 1, sizeof(png), f) : 0;
    if (f) fclose(f);
    static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char base64[1024], json[2048];
    size_t n = 0;
    for (size_t i = 0; i < size; i += 3) {
        unsigned v = (unsigned)png[i] << 16 | (i + 1 < size ? (unsigned)png[i + 1] << 8 : 0) | (i + 2 < size ? png[i + 2] : 0);
        base64[n++] = B64[v >> 18]; base64[n++] = B64[v >> 12 & 63];
        base64[n++] = i + 1 < size ? B64[v >> 6 & 63] : '='; base64[n++] = i + 2 < size ? B64[v & 63] : '=';
    }
    base64[n] = '\0';
    snprintf(json, sizeof(json),
             "{\"modelVersion\":2,\"piskel\":{\"name\":\"x\",\"fps\":5,\"width\":2,\"height\":2,\"layers\":[\"{\\\"name\\\":\\\"a\\\","
             "\\\"opacity\\\":1,\\\"frameCount\\\":2,\\\"chunks\\\":[{\\\"layout\\\":[[0],[1]],\\\"base64PNG\\\":"
             "\\\"data:image/png;base64,%s\\\"}]}\"]}}", base64);
    write_bytes(DIR "/x.piskel", json, strlen(json));
    OPXArt art;
    CHECK(opx_art_load(&art, DIR "/x.piskel", AUTO));
    CHECK(art.frameCount == 2 && art.frameW == 2 && near(art.durations[0], 0.2f));
    CHECK(red(&art, 0, 0, 0) == 10 && red(&art, 1, 1, 1) == 20);
    opx_art_free(&art);
}

static const OPXPixelArt BLOB = {
    .rows   = {"ab", ".a", "bb", "b."},
    .frameH = 2,
    .fps    = 4,
    .colors = {{'a', 0x102030}, {'b', 0x405060}},
    .clips  = {{"still", 0, 1}, {"move", 0, 2}},
};

static void test_pixels(void) {
    OPXArt art;
    CHECK(opx_art_from_pixels(&art, "blob", &BLOB));
    CHECK(art.frameCount == 2 && art.frameW == 2 && art.frameH == 2 && near(art.durations[0], 0.25f));
    CHECK(red(&art, 0, 0, 0) == 0x10 && red(&art, 0, 0, 1) == -1 && red(&art, 1, 1, 0) == 0x40);

    // Clips named in code
    CHECK(opx_art_clip(&art, "second", 1, 1, 2.0f));
    CHECK(near(opx_art_find_clip(&art, "second")->fps, 2.0f) && opx_art_find_clip(&art, "second")->fromCode);
    CHECK(near(art.durations[1], 0.25f));             // other clips keep the frame's own timing
    CHECK(!opx_art_clip(&art, "far", 1, 2, 0));       // past the end
    CHECK(!opx_art_clip(&art, "", 0, 1, 0));
    opx_art_free(&art);
}

static void test_playing(void) {
    OPXArt art;
    const OPXPixelArt four = {.rows = {"a", "a", "a", "a"}, .frameH = 1, .fps = 10, .colors = {{'a', 0xFFFFFF}}};
    CHECK(opx_art_from_pixels(&art, "four", &four));

    OPXArtPlayer p = {0};
    CHECK(opx_art_frame(&p) == 0);      // nothing playing yet
    opx_art_update(&p, 1.0f);
    opx_art_play(&p, &art, NULL);
    opx_art_update(&p, 0.15f);
    CHECK(opx_art_frame(&p) == 1);
    opx_art_play(&p, &art, NULL);       // already playing: carries on
    CHECK(opx_art_frame(&p) == 1);
    opx_art_update(&p, 100.0f);         // whole rounds later, the same place
    CHECK(opx_art_frame(&p) == 1);

    opx_art_play_once(&p, &art, NULL);  // from the start
    CHECK(opx_art_frame(&p) == 0 && !p.finished);
    opx_art_update(&p, 10.0f);
    CHECK(opx_art_frame(&p) == 3 && p.finished);
    opx_art_restart(&p);
    CHECK(opx_art_frame(&p) == 0 && !p.finished);

    opx_art_clip(&art, "swing", 0, 4, 10);
    art.clips[0].direction = OPX_ART_PINGPONG;
    opx_art_play(&p, &art, "swing");
    const int expected[8] = {0, 1, 2, 3, 2, 1, 0, 1};
    opx_art_update(&p, 0.05f);          // the middle of each frame
    for (int i = 0; i < 8; i++) { CHECK(opx_art_frame(&p) == expected[i]); opx_art_update(&p, 0.1f); }

    art.clips[0].direction = OPX_ART_REVERSE;
    memset(&p, 0, sizeof(p));
    opx_art_play(&p, &art, "Swing");
    CHECK(opx_art_frame(&p) == 3);
    opx_art_free(&art);
}

int main(void) {
    mkdir("build", 0755);
    mkdir(DIR, 0755);
    printf("(messages about damaged and missing pictures are expected)\n");
    test_png_names();
    test_folder();
    test_sheet_json();
    test_gif();
    test_piskel();
    test_pixels();
    test_playing();
    test_aseprite();
    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
