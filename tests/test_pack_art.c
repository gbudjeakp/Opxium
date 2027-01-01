// Tests for the program `opxium share` packs folders of animation frames with (tools/pack_art.c)
#include "system.h"
#define main pack_art_main
#include "../tools/pack_art.c"
#undef main

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static char root[512];

static const char* at(const char* relative) {
    static char paths[4][PATH_CAP];
    static int next = 0;
    char* path = paths[next++ % 4];
    CHECK(join(path, root, relative));
    return path;
}

static bool there(const char* relative) { struct stat st; return stat(at(relative), &st) == 0; }

// A w x h picture with a 5x7 block at (x, y)
static void picture(const char* relative, int w, int h, int x, int y, int value) {
    unsigned char* rgba = calloc((size_t)(w * h), 4);
    for (int i = 0; i < 35; i++) {
        unsigned char* p = rgba + ((y + i / 5) * w + x + i % 5) * 4;
        p[0] = (unsigned char)value; p[1] = (unsigned char)(i * 7); p[3] = i % 3 ? 255 : 120;
    }
    CHECK(stbi_write_png(at(relative), w, h, 4, rgba, w * 4));
    free(rgba);
}

static void make_hero(const char* folder) {
    char file[256];
    mkdir(at(folder), 0755);
    for (int i = 1; i <= 12; i++) {
        snprintf(file, sizeof(file), "%s/walk_%d.png", folder, i);
        picture(file, 48, 40 + i % 2, 3 * (i % 4), 20, 100 + i % 4);   // every picture three times, at two heights
    }
    snprintf(file, sizeof(file), "%s/hurt.png", folder);
    picture(file, 48, 40, 30, 1, 9);
}

static void write_text(const char* relative, const char* text) {
    FILE* f = fopen(at(relative), "wb");
    CHECK(f && fputs(text, f) >= 0);
    if (f) fclose(f);
}

int main(void) {
    CHECK(make_temp_dir(root, sizeof(root), "opxium-pack"));
    make_hero("hero");
    make_hero("before");    // the same, kept out of the way to compare with
    write_text("before/keep.json", "{}");
    write_text("hero/license.txt", "CC0");

    // Not frames, so left alone: single pictures, a strip, a folder that also has a sheet
    mkdir(at("items"), 0755);
    picture("items/sword.png", 32, 32, 4, 4, 1);
    picture("items/apple.png", 32, 32, 4, 4, 2);
    picture("items/key_1.png", 32, 32, 4, 4, 3);
    mkdir(at("strips"), 0755);
    picture("strips/run_1.png", 32, 32, 0, 0, 1);
    picture("strips/run_2.png", 32, 32, 0, 0, 1);
    picture("strips/Jump.png", 64, 32, 0, 0, 1);

    char program[] = "pack_art";
    char* arguments[] = {program, root, NULL};
    CHECK(pack_art_main(2, arguments) == 0);

    CHECK(there("hero/_packed.png") && there("hero/_packed.json") && there("hero/license.txt"));
    CHECK(!there("hero/walk_1.png") && !there("hero/hurt.png") && !there("hero/.pack_art"));
    CHECK(there("items/sword.png") && there("items/key_1.png") && !there("items/_packed.png"));
    CHECK(there("strips/Jump.png") && !there("strips/_packed.json") && there("before/walk_1.png"));

    // The folder is the same art as before
    OPXArt now, old;
    CHECK(opx_art_load(&now, at("hero"), (OPXArtCut){0}) && opx_art_load(&old, at("before"), (OPXArtCut){0}));
    CHECK(now.frameCount == 13 && old.frameCount == 13 && now.frameW == old.frameW && now.frameH == old.frameH);
    const OPXArtClip* walk = opx_art_find_clip(&now, "walk");
    CHECK(walk && walk->count == 12 && opx_art_find_clip(&now, "hurt"));
    for (int i = 0; i < 13; i++)
        for (int y = 0; y < old.frameH; y++)
            for (int x = 0; x < old.frameW; x++)
                CHECK(same_pixel(opx_art_pixel(&now, i, x, y), opx_art_pixel(&old, i, x, y)));
    opx_art_free(&now);
    opx_art_free(&old);

    // And so is each file by its own name, which is gone
    CHECK(opx_art_exists(at("hero/walk_7.png")) && !opx_art_exists(at("hero/walk_13.png")));
    CHECK(opx_art_load(&now, at("hero/walk_7.png"), (OPXArtCut){0}) && opx_art_load(&old, at("before/walk_7.png"), (OPXArtCut){0}));
    CHECK(now.frameW == 48 && now.frameH == 41 && old.frameH == 41);
    for (int y = 0; y < 41; y++)
        for (int x = 0; x < 48; x++) CHECK(same_pixel(opx_art_pixel(&now, 0, x, y), opx_art_pixel(&old, 0, x, y)));
    opx_art_free(&now);
    opx_art_free(&old);
    opx_art_forget_packed();

    CHECK(pack_art_main(2, arguments) == 0 && there("hero/_packed.json"));   // again changes nothing
    opx_art_forget_packed();
    remove_temp_dir(root);
    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
