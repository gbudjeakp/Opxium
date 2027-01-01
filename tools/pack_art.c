// Packs folders of animation frames for `opxium share`: walk_1.png, walk_2.png, ... become one
// picture, _packed.png, with each different frame in it once and without empty edges, and
// _packed.json that says what was where. The engine reads such a folder as if the files were still
// there (src/art/art_file.c), so the game's code stays the same.
//
//     pack_art <folder>
//
// It DELETES the pictures it has packed, so share.sh only gives it the copy that goes to players.
// Before it does, it reads everything back and compares every pixel.
//
// Only folders that are clearly frames are packed: every picture in it is a PNG of one frame and at
// least half of them are numbered. Others (a strip for each clip, Aseprite files) are few files
// already and stay as they are.

#ifndef __APPLE__
#define _DEFAULT_SOURCE   // opendir and stat under -std=c11
#endif

#include "../src/art/art_internal.h"
#include "cJSON.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define make_folder(path) _mkdir(path)
#define remove_folder(path) _rmdir(path)
#else
#include <unistd.h>
#define make_folder(path) mkdir(path, 0755)
#define remove_folder(path) rmdir(path)
#endif

#define PATH_CAP 1100
#define DISK_BLOCK 4096.0   // what even the smallest file takes on most disks

typedef struct { int folders, files; double before, after; } Totals;

static bool join(char* out, const char* folder, const char* name) {
    return snprintf(out, PATH_CAP, "%s/%s", folder, name) < PATH_CAP;
}

static double file_size(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 ? (double)st.st_size : 0;
}

static double on_disk(double size) { return (double)((long long)(size / DISK_BLOCK) + 1) * DISK_BLOCK; }

static bool ends_with(const char* name, const char* end) {
    size_t n = strlen(name), e = strlen(end);
    if (n < e) return false;
    for (size_t i = 0; i < e; i++)
        if (tolower((unsigned char)name[n - e + i]) != end[i]) return false;
    return true;
}

// How many PNG files the folder has, or 0 if it also has something that makes it more than frames
static int count_frames(const char* folder) {
    DIR* dir = opendir(folder);
    int count = 0;
    bool plain = dir != NULL;
    for (struct dirent* e; plain && (e = readdir(dir));) {
        if (e->d_name[0] == '.') continue;
        if (ends_with(e->d_name, ".png")) count++;
        else if (ends_with(e->d_name, ".json") || ends_with(e->d_name, ".gif") || ends_with(e->d_name, ".ase") ||
                 ends_with(e->d_name, ".aseprite") || ends_with(e->d_name, ".piskel")) plain = false;
    }
    if (dir) closedir(dir);
    return plain ? count : 0;
}

static bool same_pixel(const unsigned char* a, const unsigned char* b) {
    const bool seenA = a && a[3], seenB = b && b[3];   // the colour of a see-through pixel is never seen
    return seenA == seenB && (!seenA || memcmp(a, b, 4) == 0);
}

// Whether the packed folder gives the same frames and clips, all together and file by file
static bool same_art(const OPXRawArt* raw, const OPXArt* art, const char* packedFolder) {
    OPXArt back;
    if (!opx_art_load(&back, packedFolder, (OPXArtCut){0})) return false;
    bool same = back.frameCount == art->frameCount && back.frameW == art->frameW && back.frameH == art->frameH &&
                back.clipCount == art->clipCount;
    for (int i = 0; same && i < art->clipCount; i++) {
        const OPXArtClip* a = &art->clips[i];
        const OPXArtClip* b = &back.clips[i];
        same = strcmp(a->name, b->name) == 0 && a->first == b->first && a->count == b->count &&
               a->direction == b->direction && a->once == b->once;
    }
    for (int i = 0; same && i < art->frameCount; i++) {
        float d = back.durations[i] - art->durations[i];
        same = d < 0.001f && d > -0.001f;
        for (int y = 0; same && y < art->frameH; y++)
            for (int x = 0; same && x < art->frameW; x++)
                same = same_pixel(opx_art_pixel(art, i, x, y), opx_art_pixel(&back, i, x, y));
    }
    opx_art_free(&back);

    for (int i = 0; same && i < raw->frameCount; i++) {
        const OPXRawFrame* f = &raw->frames[i];
        char path[PATH_CAP];
        int w = 0, h = 0;
        unsigned char* pixels = join(path, packedFolder, f->file) ? opx_art_read_png(path, &w, &h) : NULL;
        same = pixels && w == f->w && h == f->h;
        for (size_t p = 0; same && p < (size_t)w * (size_t)h; p++) same = same_pixel(f->rgba + p * 4, pixels + p * 4);
        free(pixels);
    }
    return same;
}

static void add_box(cJSON* to, const char* name, int x, int y, int w, int h) {
    cJSON* box = cJSON_AddObjectToObject(to, name);
    cJSON_AddNumberToObject(box, "x", x);
    cJSON_AddNumberToObject(box, "y", y);
    cJSON_AddNumberToObject(box, "w", w);
    cJSON_AddNumberToObject(box, "h", h);
}

// The same kind of JSON Aseprite exports
static bool write_json(const OPXRawArt* raw, const OPXArt* art, const char* path) {
    static const char* const DIRECTIONS[] = {"forward", "reverse", "pingpong"};
    cJSON* doc = cJSON_CreateObject();
    cJSON* frames = cJSON_AddArrayToObject(doc, "frames");
    for (int i = 0; i < art->frameCount; i++) {
        const OPXRawFrame* f = &raw->frames[i];
        const int left = (art->frameW - f->w) / 2, top = art->frameH - f->h;   // where opx_raw_pack stands it
        OPXTrimmedFrame t;
        if (art->trimmed) {
            t = art->trimmed[i];
        } else {
            OPXRect cell = opx_sheet_frame(&art->sheet, i);
            t = (OPXTrimmedFrame){(int)cell.x + left, (int)cell.y + top, f->w, f->h, left, top};
        }
        const bool empty = t.w == 0;
        cJSON* item = cJSON_CreateObject();
        cJSON_AddItemToArray(frames, item);
        cJSON_AddStringToObject(item, "filename", f->file);
        add_box(item, "frame", t.x, t.y, t.w, t.h);
        add_box(item, "spriteSourceSize", empty ? 0 : t.left - left, empty ? 0 : t.top - top, t.w, t.h);
        cJSON* size = cJSON_AddObjectToObject(item, "sourceSize");
        cJSON_AddNumberToObject(size, "w", f->w);
        cJSON_AddNumberToObject(size, "h", f->h);
        cJSON_AddNumberToObject(item, "duration", (int)(f->seconds * 1000.0f + 0.5f));
    }
    cJSON* meta = cJSON_AddObjectToObject(doc, "meta");
    cJSON_AddStringToObject(meta, "image", OPX_ART_PACKED ".png");
    cJSON* tags = cJSON_AddArrayToObject(meta, "frameTags");
    for (int i = 0; i < art->clipCount; i++) {
        const OPXArtClip* c = &art->clips[i];
        cJSON* tag = cJSON_CreateObject();
        cJSON_AddItemToArray(tags, tag);
        cJSON_AddStringToObject(tag, "name", c->name);
        cJSON_AddNumberToObject(tag, "from", c->first);
        cJSON_AddNumberToObject(tag, "to", c->first + c->count - 1);
        cJSON_AddStringToObject(tag, "direction", DIRECTIONS[c->direction]);
        if (c->once) cJSON_AddStringToObject(tag, "repeat", "1");
    }
    char* text = cJSON_PrintUnformatted(doc);
    cJSON_Delete(doc);
    FILE* f = text ? fopen(path, "wb") : NULL;
    bool ok = f && fputs(text, f) >= 0;
    if (f && fclose(f) != 0) ok = false;
    cJSON_free(text);
    return ok;
}

static bool looks_like_frames(const OPXRawArt* raw, int files) {
    if (raw->frameCount != files) return false;   // a file with more than one frame: a strip or a grid
    for (int i = 0; i < raw->frameCount; i++)
        if (!raw->frames[i].file || (i > 0 && strcmp(raw->frames[i].file, raw->frames[i - 1].file) == 0)) return false;
    int numbered = 0;
    for (int i = 0; i < raw->clipCount; i++)
        if (raw->clips[i].count > 1) numbered += raw->clips[i].count;
    return numbered * 2 >= files;
}

static void pack_folder(const char* folder, Totals* totals) {
    const int files = count_frames(folder);
    if (files < 2) return;
    OPXRawArt raw = {0};
    OPXArt art = {0};
    raw.name = folder;
    char check[PATH_CAP], tempPng[PATH_CAP], tempJson[PATH_CAP], png[PATH_CAP], json[PATH_CAP], file[PATH_CAP];
    if (!opx_raw_read(&raw, folder, (OPXArtCut){0}) || !looks_like_frames(&raw, files) || !opx_raw_pack(&raw, &art)) {
        opx_raw_free(&raw);
        return;
    }
    // Made in a folder inside it first, where it can be tried out without the files it replaces
    bool ok = join(check, folder, ".pack_art") && join(tempPng, check, OPX_ART_PACKED ".png") &&
              join(tempJson, check, OPX_ART_PACKED ".json") && join(png, folder, OPX_ART_PACKED ".png") &&
              join(json, folder, OPX_ART_PACKED ".json") && file_size(png) == 0 && make_folder(check) == 0;
    if (ok) {
        stbi_write_png_compression_level = 20;
        ok = stbi_write_png(tempPng, art.imageW, art.imageH, 4, art.pixels, art.imageW * 4) != 0 &&
             write_json(&raw, &art, tempJson) && same_art(&raw, &art, check);
        opx_art_forget_packed();
        if (!ok) fprintf(stderr, "%s: could not be packed; its files go along as they are\n", folder);

        double before = 0, beforeDisk = 0, after = file_size(tempPng) + file_size(tempJson);
        for (int i = 0; i < raw.frameCount; i++) {
            double size = join(file, folder, raw.frames[i].file) ? file_size(file) : 0;
            before += size;
            beforeDisk += on_disk(size);
        }
        if (on_disk(file_size(tempPng)) + on_disk(file_size(tempJson)) >= beforeDisk) ok = false;   // nothing gained
        if (ok) ok = rename(tempPng, png) == 0 && rename(tempJson, json) == 0;
        if (ok) {
            for (int i = 0; i < raw.frameCount; i++)
                if (join(file, folder, raw.frames[i].file)) remove(file);
            totals->folders++;
            totals->files += files;
            totals->before += before;
            totals->after += after;
        } else {
            remove(png);   // these two are only ever made here: count_frames turns down a folder with a JSON
            remove(json);
        }
        remove(tempPng);
        remove(tempJson);
        remove_folder(check);
    }
    opx_art_free(&art);
    opx_raw_free(&raw);
}

static void walk(const char* folder, Totals* totals) {
    DIR* dir = opendir(folder);
    if (!dir) return;
    for (struct dirent* e; (e = readdir(dir));) {
        char path[PATH_CAP];
        struct stat st;
        if (e->d_name[0] != '.' && join(path, folder, e->d_name) && stat(path, &st) == 0 && S_ISDIR(st.st_mode)) walk(path, totals);
    }
    closedir(dir);
    pack_folder(folder, totals);
}

int main(int argc, char** argv) {
    if (argc != 2) {
        fprintf(stderr, "Usage: %s <folder>   (replaces the pictures in it: give it a copy)\n", argv[0]);
        return 1;
    }
    Totals totals = {0};
    walk(argv[1], &totals);
    if (totals.folders)
        printf("Packed %d pictures from %d folder%s: %.0f KB became %.0f KB\n", totals.files, totals.folders,
               totals.folders == 1 ? "" : "s", totals.before / 1024, totals.after / 1024);
    return 0;
}
