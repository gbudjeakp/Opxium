#ifndef __APPLE__
#define _DEFAULT_SOURCE   // opendir and stat under -std=c11
#endif

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_GIF
#include <stb_image.h>

#include "art_internal.h"
#include "cJSON.h"
#include "../core/platform.h"
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

// Works out what kind of file it has been given and turns it into frames and clips. Aseprite
// files are big enough to have a file of their own, aseprite.c.

#define PATH_CAP 1100

static bool read_art(OPXRawArt* raw, const char* path, OPXArtCut cut, int depth);

// ── Packed folders ────────────────────────────────────────────────────────────
// `opxium share` turns a folder of pictures into _packed.png and _packed.json. A game may still ask
// for one of the files that were in it, so those are found in there by their name.

static cJSON* open_sheet_json(const char* path);
static int int_of(const cJSON* object, const char* name, int fallback);

typedef struct {
    char           path[PATH_CAP];   // of the JSON; "" when nothing is kept
    cJSON*         doc;
    unsigned char* pixels;           // read when first needed
    int            w, h;
} Packed;   // the last one used: a game often loads a folder's files one after the other

// The thread that reads ahead (src/core/loader.c) has one of its own. `_Thread_local` would need an
// extra library on Windows.
static Packed packedOf[2];
static uintptr_t gameThread;      // set before the other one starts, so both can read it
static bool      readingAhead;
static bool is_reader(void) { return readingAhead && opx_platform_thread_id() != gameThread; }
#define packed (packedOf[is_reader() ? 1 : 0])

void opx_art_reading_ahead(bool on) {
    gameThread = opx_platform_thread_id();
    readingAhead = on;
}

void opx_art_forget_packed(void) {
    cJSON_Delete(packed.doc);
    stbi_image_free(packed.pixels);
    memset(&packed, 0, sizeof(packed));
}

// The packed picture of the folder a file was in and what it says about that file, or NULL
static const cJSON* find_packed(const char* path) {
    const char* slash = strrchr(path, '/');
    const char* base = slash ? slash + 1 : path;
    char json[PATH_CAP];
    if (snprintf(json, sizeof(json), "%.*s" OPX_ART_PACKED ".json", (int)(base - path), path) >= (int)sizeof(json)) return NULL;
    if (strcmp(packed.path, json) != 0) {
        cJSON* doc = open_sheet_json(json);
        if (!doc) return NULL;
        opx_art_forget_packed();
        snprintf(packed.path, sizeof(packed.path), "%s", json);
        packed.doc = doc;
    }
    const cJSON* item;
    cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(packed.doc, "frames")) {
        const cJSON* name = cJSON_GetObjectItemCaseSensitive(item, "filename");
        if (cJSON_IsString(name) && strcmp(name->valuestring, base) == 0) return item;
    }
    return NULL;
}

unsigned char* opx_art_read_png(const char* path, int* width, int* height) {
    int channels;
    unsigned char* pixels = stbi_load(path, width, height, &channels, 4);
    if (pixels) return pixels;
    const cJSON* item = find_packed(path);
    if (!item) return NULL;
    if (!packed.pixels) {
        char picture[PATH_CAP];
        snprintf(picture, sizeof(picture), "%.*s.png", (int)(strlen(packed.path) - 5), packed.path);
        packed.pixels = stbi_load(picture, &packed.w, &packed.h, &channels, 4);
        if (!packed.pixels) return NULL;
    }
    const cJSON* box  = cJSON_GetObjectItemCaseSensitive(item, "frame");
    const cJSON* at   = cJSON_GetObjectItemCaseSensitive(item, "spriteSourceSize");
    const cJSON* full = cJSON_GetObjectItemCaseSensitive(item, "sourceSize");
    *width  = int_of(full, "w", 0);
    *height = int_of(full, "h", 0);
    const int x = int_of(box, "x", 0), y = int_of(box, "y", 0), w = int_of(box, "w", 0), h = int_of(box, "h", 0);
    const int left = int_of(at, "x", 0), top = int_of(at, "y", 0);
    if (*width < 1 || *height < 1 || *width > OPX_ART_MAX_SHEET || *height > OPX_ART_MAX_SHEET || w < 0 || h < 0 || x < 0 || y < 0 ||
        left < 0 || top < 0 || w > packed.w - x || h > packed.h - y || left > *width - w || top > *height - h) return NULL;
    pixels = calloc((size_t)*width * (size_t)*height, 4);
    for (int row = 0; pixels && row < h; row++)
        memcpy(pixels + ((size_t)(top + row) * (size_t)*width + (size_t)left) * 4,
               packed.pixels + ((size_t)(y + row) * (size_t)packed.w + (size_t)x) * 4, (size_t)w * 4);
    return pixels;
}

bool opx_art_exists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 || find_packed(path) != NULL;
}

// ── Small helpers ─────────────────────────────────────────────────────────────

static unsigned char* read_file(const char* path, size_t* size) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long length = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char* data = length >= 0 && length < INT32_MAX ? malloc((size_t)length + 1) : NULL;
    if (data && fread(data, 1, (size_t)length, f) != (size_t)length) { free(data); data = NULL; }
    fclose(f);
    if (data) { data[length] = 0; *size = (size_t)length; }
    return data;
}

static bool file_exists(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static bool has_extension(const char* path, const char* extension) {
    size_t n = strlen(path), e = strlen(extension);
    if (n < e) return false;
    for (size_t i = 0; i < e; i++)
        if (tolower((unsigned char)path[n - e + i]) != extension[i]) return false;
    return true;
}

static const char* base_name(const char* path) {
    const char* slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

// Length of the file name without ".png"
static size_t stem_length(const char* base) {
    const char* dot = strrchr(base, '.');
    return dot && dot != base ? (size_t)(dot - base) : strlen(base);
}

// Copies part of a picture. Parts outside it come out see-through.
static unsigned char* crop(const unsigned char* from, int fromW, int fromH, int x, int y, int w, int h) {
    unsigned char* out = w > 0 && h > 0 && w <= OPX_ART_MAX_SHEET && h <= OPX_ART_MAX_SHEET
                             ? calloc((size_t)w * (size_t)h, 4) : NULL;
    for (int row = 0; out && row < h; row++) {
        for (int col = 0; col < w; col++) {
            int sx = x + col, sy = y + row;
            if (sx < 0 || sy < 0 || sx >= fromW || sy >= fromH) continue;
            memcpy(out + ((size_t)row * (size_t)w + (size_t)col) * 4,
                   from + ((size_t)sy * (size_t)fromW + (size_t)sx) * 4, 4);
        }
    }
    return out;
}

// ── What a file name says about how the picture is cut ────────────────────────

typedef struct { int cellW, cellH, strip; size_t nameLength; } NameHint;

static int read_number(const char** p, const char* end) {
    int value = 0;
    while (*p < end && isdigit((unsigned char)**p) && value < 100000) value = value * 10 + (*(*p)++ - '0');
    return value;
}

// "run_strip8" -> 8 frames, "tiles_16x16" or "Run (32x32)" -> frames of that size.
// nameLength is what is left of the name without it: "run", "tiles", "Run".
static NameHint name_hint(const char* base, size_t length) {
    NameHint hint = {0, 0, 0, length};
    const char* end = base + length;
    const char* tail = end;
    if (tail > base && tail[-1] == ')') tail--;

    const char* p = tail;
    while (p > base && isdigit((unsigned char)p[-1])) p--;
    if (p == tail || p == base) return hint;

    const char* start = NULL;
    if (p[-1] == 'x' || p[-1] == 'X') {
        const char* second = p;
        const char* first = p - 1;
        while (first > base && isdigit((unsigned char)first[-1])) first--;
        if (first == p - 1) return hint;
        // A name has to come first, or something to set the size apart: "img16x16" is fine too
        start = first;
        hint.cellW = read_number(&first, p - 1);
        hint.cellH = read_number(&second, tail);
        if (hint.cellW < 1 || hint.cellH < 1) return (NameHint){0, 0, 0, length};
    } else if (p - base >= 5 && (memcmp(p - 5, "strip", 5) == 0 || memcmp(p - 5, "Strip", 5) == 0)) {
        start = p - 5;
        hint.strip = read_number(&p, tail);
        if (hint.strip < 1) return (NameHint){0, 0, 0, length};
    } else {
        return hint;
    }
    while (start > base && strchr("_- (.", start[-1])) start--;
    hint.nameLength = start > base ? (size_t)(start - base) : 0;
    return hint;
}

// The part of "walk_03" or "walk (3)" before the number; *number is -1 if there is none
static size_t numbered_name(const char* name, size_t length, int* number) {
    size_t end = length;
    if (end > 0 && name[end - 1] == ')') end--;
    size_t digits = end;
    while (digits > 0 && isdigit((unsigned char)name[digits - 1])) digits--;
    if (digits == end) { *number = -1; return length; }
    const char* p = name + digits;
    *number = read_number(&p, name + end);
    while (digits > 0 && strchr("_- (.", name[digits - 1])) digits--;
    return digits;
}

// ── PNG ───────────────────────────────────────────────────────────────────────

static bool add_grid(OPXRawArt* raw, const unsigned char* pixels, int w, int h, OPXArtCut cut) {
    int columns = (w + cut.spacing) / (cut.cellW + cut.spacing), rows = (h + cut.spacing) / (cut.cellH + cut.spacing);
    if (columns < 1 || rows < 1) {
        fprintf(stderr, "[Opxium Art] %s is %dx%d, too small for %dx%d frames\n", raw->name, w, h, cut.cellW, cut.cellH);
        return false;
    }
    if (columns * (cut.cellW + cut.spacing) - cut.spacing != w || rows * (cut.cellH + cut.spacing) - cut.spacing != h)
        fprintf(stderr, "[Opxium Art] %s: %dx%d does not divide evenly into %dx%d frames; is that the right size?\n",
                raw->name, w, h, cut.cellW, cut.cellH);
    for (int i = 0; i < columns * rows; i++)
        if (!opx_raw_add_frame(raw, cut.cellW, cut.cellH, 0.0f,
                               crop(pixels, w, h, (i % columns) * (cut.cellW + cut.spacing),
                                    (i / columns) * (cut.cellH + cut.spacing), cut.cellW, cut.cellH)))
            return false;
    return true;
}

static bool read_png(OPXRawArt* raw, const char* path, OPXArtCut cut, bool inFolder) {
    int w, h;
    unsigned char* pixels = opx_art_read_png(path, &w, &h);
    if (!pixels) {
        fprintf(stderr, "[Opxium Art] Cannot read %s: %s\n", path, stbi_failure_reason());
        return false;
    }
    const char* base = base_name(path);
    NameHint hint = name_hint(base, stem_length(base));
    // Told how it is cut: often tiles, and other code may count on the grid
    if (!inFolder && (cut.cellW > 0 || hint.cellW > 0)) raw->grid = true;
    if (cut.cellW <= 0 || cut.cellH <= 0) {
        cut = (OPXArtCut){w, h, 0};
        if (hint.strip > 0) {
            if (w % hint.strip != 0)
                fprintf(stderr, "[Opxium Art] %s: %d pixels wide is not %d equal frames\n", raw->name, w, hint.strip);
            cut.cellW = w / hint.strip > 0 ? w / hint.strip : 1;
        } else if (hint.cellW > 0) {
            cut.cellW = hint.cellW;
            cut.cellH = hint.cellH;
        } else if (inFolder && w > h && w % h == 0) {
            int number;
            numbered_name(base, stem_length(base), &number);
            if (number < 0) cut.cellW = h;   // "Run.png" among others: a strip of square frames
        }
    }
    bool ok = add_grid(raw, pixels, w, h, cut);
    stbi_image_free(pixels);
    return ok;
}

// ── GIF ───────────────────────────────────────────────────────────────────────

static bool read_gif(OPXRawArt* raw, const unsigned char* data, size_t size) {
    int w, h, count, channels;
    int* delays = NULL;
    unsigned char* pixels = stbi_load_gif_from_memory(data, (int)size, &delays, &w, &h, &count, &channels, 4);
    if (!pixels) {
        fprintf(stderr, "[Opxium Art] Cannot read %s: %s\n", raw->name, stbi_failure_reason());
        return false;
    }
    bool ok = true;
    for (int i = 0; ok && i < count; i++)
        ok = opx_raw_add_frame(raw, w, h, delays ? (float)delays[i] / 1000.0f : 0.0f,
                               crop(pixels, w, h * count, 0, i * h, w, h));
    stbi_image_free(pixels);
    stbi_image_free(delays);
    return ok;
}

// ── JSON sprite sheets (Aseprite's export, TexturePacker) ─────────────────────

static int int_of(const cJSON* object, const char* name, int fallback) {
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsNumber(item) ? (int)item->valuedouble : fallback;
}

static bool read_sheet_json(OPXRawArt* raw, const char* jsonPath, const char* pngPath, const cJSON* doc) {
    const cJSON* frames = cJSON_GetObjectItemCaseSensitive(doc, "frames");
    const cJSON* meta   = cJSON_GetObjectItemCaseSensitive(doc, "meta");
    char picture[PATH_CAP];
    if (pngPath) {
        snprintf(picture, sizeof(picture), "%s", pngPath);
    } else {
        // The picture's name is in the file; it lies beside the JSON whatever folder it was exported to
        const cJSON* image = cJSON_GetObjectItemCaseSensitive(meta, "image");
        const char* name = cJSON_IsString(image) ? image->valuestring : "";
        const char* backslash = strrchr(name, '\\');
        name = base_name(backslash ? backslash + 1 : name);
        snprintf(picture, sizeof(picture), "%.*s%s", (int)(base_name(jsonPath) - jsonPath), jsonPath, name);
    }
    int w, h, channels;
    unsigned char* pixels = stbi_load(picture, &w, &h, &channels, 4);
    if (!pixels) {
        fprintf(stderr, "[Opxium Art] %s: cannot read its picture %s\n", raw->name, picture);
        return false;
    }

    const cJSON* tags = cJSON_GetObjectItemCaseSensitive(meta, "frameTags");
    const bool named = cJSON_IsArray(tags) && cJSON_GetArraySize(tags) > 0;
    bool ok = true;
    char runName[OPX_ART_NAME_MAX] = "";
    const int firstFrame = raw->frameCount;   // clips count from here
    int runStart = firstFrame;

    const cJSON* item;
    cJSON_ArrayForEach(item, frames) {
        const cJSON* box = cJSON_GetObjectItemCaseSensitive(item, "frame");
        if (!cJSON_IsObject(box)) { ok = false; break; }
        int fw = int_of(box, "w", 0), fh = int_of(box, "h", 0);
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(item, "rotated"))) {
            fprintf(stderr, "[Opxium Art] %s: has rotated frames; export it with rotation off\n", raw->name);
            ok = false;
            break;
        }
        // Trimmed frames go back to where they were in the full picture
        const cJSON* source = cJSON_GetObjectItemCaseSensitive(item, "sourceSize");
        const cJSON* placed = cJSON_GetObjectItemCaseSensitive(item, "spriteSourceSize");
        int px = int_of(placed, "x", 0), py = int_of(placed, "y", 0);
        int fullW = int_of(source, "w", fw), fullH = int_of(source, "h", fh);
        unsigned char* frame = NULL;
        if (px >= 0 && py >= 0 && fw >= 0 && fh >= 0 && px <= fullW - fw && py <= fullH - fh) {
            frame = fullW > 0 && fullH > 0 && fullW <= OPX_ART_MAX_SHEET && fullH <= OPX_ART_MAX_SHEET
                        ? calloc((size_t)fullW * (size_t)fullH, 4) : NULL;
            unsigned char* part = frame && fw && fh ? crop(pixels, w, h, int_of(box, "x", 0), int_of(box, "y", 0), fw, fh) : NULL;
            for (int y = 0; part && y < fh; y++)
                memcpy(frame + ((size_t)(py + y) * (size_t)fullW + (size_t)px) * 4, part + (size_t)y * (size_t)fw * 4, (size_t)fw * 4);
            free(part);
        }
        if (!frame) { ok = false; break; }

        // Without tags the names say it: walk_0, walk_1, idle_0 ...
        const cJSON* filename = cJSON_GetObjectItemCaseSensitive(item, "filename");
        const char* name = cJSON_IsString(filename) ? filename->valuestring : item->string;
        if (!named && name) {
            const char* base = base_name(name);
            int number;
            size_t length = numbered_name(base, stem_length(base), &number);
            char clip[OPX_ART_NAME_MAX];
            snprintf(clip, sizeof(clip), "%.*s", (int)length, base);
            if (strcmp(clip, runName) != 0) {
                if (runName[0]) ok = opx_raw_add_clip(raw, runName, strlen(runName), runStart - firstFrame, raw->frameCount - runStart, OPX_ART_FORWARD, false);
                snprintf(runName, sizeof(runName), "%s", clip);
                runStart = raw->frameCount;
            }
        }
        ok = opx_raw_add_frame(raw, fullW, fullH, (float)int_of(item, "duration", 0) / 1000.0f, frame) && ok;
        if (!ok) break;
    }
    if (ok && runName[0])
        ok = opx_raw_add_clip(raw, runName, strlen(runName), runStart - firstFrame, raw->frameCount - runStart, OPX_ART_FORWARD, false);
    if (ok && named) {
        cJSON_ArrayForEach(item, tags) {
            const cJSON* name = cJSON_GetObjectItemCaseSensitive(item, "name");
            const cJSON* dir  = cJSON_GetObjectItemCaseSensitive(item, "direction");
            const cJSON* repeat = cJSON_GetObjectItemCaseSensitive(item, "repeat");
            int from = int_of(item, "from", 0), to = int_of(item, "to", 0);
            if (!cJSON_IsString(name) || to < from || from < 0 || to >= OPX_ART_MAX_FRAMES) continue;
            OPXArtDirection direction = OPX_ART_FORWARD;
            if (cJSON_IsString(dir) && strcmp(dir->valuestring, "reverse") == 0) direction = OPX_ART_REVERSE;
            if (cJSON_IsString(dir) && strncmp(dir->valuestring, "pingpong", 8) == 0) direction = OPX_ART_PINGPONG;
            if (!opx_raw_add_clip(raw, name->valuestring, strlen(name->valuestring), from, to - from + 1, direction,
                                  cJSON_IsString(repeat) && strcmp(repeat->valuestring, "1") == 0)) { ok = false; break; }
        }
    }
    if (!ok) fprintf(stderr, "[Opxium Art] %s: could not make sense of its frames\n", raw->name);
    stbi_image_free(pixels);
    return ok;
}

// NULL if the file is missing or is some other kind of JSON
static cJSON* open_sheet_json(const char* path) {
    size_t size;
    unsigned char* text = read_file(path, &size);
    if (!text) return NULL;
    cJSON* doc = cJSON_Parse((const char*)text);
    free(text);
    const cJSON* frames = cJSON_GetObjectItemCaseSensitive(doc, "frames");
    if ((cJSON_IsArray(frames) || cJSON_IsObject(frames)) && cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(doc, "meta")))
        return doc;
    cJSON_Delete(doc);
    return NULL;
}

// ── Piskel ────────────────────────────────────────────────────────────────────
// JSON holding layers, each a string of JSON holding PNG pictures written in base64

static unsigned char* decode_base64(const char* text, size_t* size) {
    size_t length = strlen(text), n = 0;
    unsigned char* out = malloc(length * 3 / 4 + 4);
    uint32_t bits = 0;
    int have = 0;
    for (size_t i = 0; out && i < length && text[i] != '='; i++) {
        char c = text[i];
        int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
              : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) continue;
        bits = bits << 6 | (uint32_t)v;
        if ((have += 6) >= 8) out[n++] = (unsigned char)(bits >> (have -= 8));
    }
    *size = n;
    return out;
}

static void blend_over(unsigned char* to, const unsigned char* from, size_t count, float opacity) {
    for (size_t i = 0; i < count; i++, to += 4, from += 4) {
        float a = (float)from[3] / 255.0f * opacity, b = (float)to[3] / 255.0f, out = a + b * (1.0f - a);
        if (a <= 0.0f) continue;
        for (int k = 0; k < 3; k++)
            to[k] = (unsigned char)((from[k] * a + to[k] * b * (1.0f - a)) / out + 0.5f);
        to[3] = (unsigned char)(out * 255.0f + 0.5f);
    }
}

static bool piskel_layer(const cJSON* layer, unsigned char** frames, int frameCount, int w, int h) {
    float opacity = 1.0f;
    const cJSON* o = cJSON_GetObjectItemCaseSensitive(layer, "opacity");
    if (cJSON_IsNumber(o)) opacity = (float)o->valuedouble;
    const cJSON* chunk;
    cJSON_ArrayForEach(chunk, cJSON_GetObjectItemCaseSensitive(layer, "chunks")) {
        const cJSON* png = cJSON_GetObjectItemCaseSensitive(chunk, "base64PNG");
        const cJSON* layout = cJSON_GetObjectItemCaseSensitive(chunk, "layout");
        const char* comma = cJSON_IsString(png) ? strchr(png->valuestring, ',') : NULL;
        if (!comma) return false;
        size_t size;
        unsigned char* data = decode_base64(comma + 1, &size);
        int pw, ph, channels;
        unsigned char* pixels = data ? stbi_load_from_memory(data, (int)size, &pw, &ph, &channels, 4) : NULL;
        free(data);
        if (!pixels) return false;
        int column = 0;
        const cJSON* list;
        cJSON_ArrayForEach(list, layout) {   // layout[column][row] is a frame number
            int row = 0;
            const cJSON* index;
            cJSON_ArrayForEach(index, list) {
                int f = cJSON_IsNumber(index) ? (int)index->valuedouble : -1;
                if (f >= 0 && f < frameCount && column < OPX_ART_MAX_FRAMES && row < OPX_ART_MAX_FRAMES) {
                    unsigned char* part = crop(pixels, pw, ph, column * w, row * h, w, h);
                    if (part) blend_over(frames[f], part, (size_t)w * (size_t)h, opacity);
                    free(part);
                }
                row++;
            }
            column++;
        }
        stbi_image_free(pixels);
    }
    return true;
}

static bool read_piskel(OPXRawArt* raw, const unsigned char* text) {
    cJSON* doc = cJSON_Parse((const char*)text);
    const cJSON* piskel = cJSON_GetObjectItemCaseSensitive(doc, "piskel");
    const cJSON* layers = cJSON_GetObjectItemCaseSensitive(piskel, "layers");
    int w = int_of(piskel, "width", 0), h = int_of(piskel, "height", 0), fps = int_of(piskel, "fps", 0);
    int count = 0;
    bool ok = cJSON_IsArray(layers) && w > 0 && h > 0 && w <= 1024 && h <= 1024;   // Piskel's own limit
    unsigned char** frames = NULL;

    const cJSON* item;
    cJSON_ArrayForEach(item, layers) {
        cJSON* layer = ok && cJSON_IsString(item) ? cJSON_Parse(item->valuestring) : NULL;
        if (!frames && layer) {
            count = int_of(layer, "frameCount", 0);
            ok = count > 0 && (double)count * w * h <= (double)OPX_ART_MAX_SHEET * OPX_ART_MAX_SHEET && count <= OPX_ART_MAX_FRAMES;
            frames = ok ? calloc((size_t)count, sizeof(*frames)) : NULL;
            for (int i = 0; frames && i < count; i++) ok = (frames[i] = calloc((size_t)w * (size_t)h, 4)) != NULL && ok;
        }
        ok = ok && layer && frames && piskel_layer(layer, frames, count, w, h);
        cJSON_Delete(layer);
    }
    if (!ok || !frames) fprintf(stderr, "[Opxium Art] %s: not a Piskel file, or it is damaged\n", raw->name);
    for (int i = 0; frames && i < count; i++) {
        if (ok) ok = opx_raw_add_frame(raw, w, h, fps > 0 ? 1.0f / (float)fps : 0.0f, frames[i]);   // owns it now
        else free(frames[i]);
    }
    ok = ok && frames;
    free(frames);
    cJSON_Delete(doc);
    return ok;
}

// ── Folders ───────────────────────────────────────────────────────────────────

typedef struct { char file[256]; size_t clipLength; int number; } FolderItem;

static int compare_items(const void* pa, const void* pb) {
    const FolderItem* a = pa;
    const FolderItem* b = pb;
    size_t shorter = a->clipLength < b->clipLength ? a->clipLength : b->clipLength;
    for (size_t i = 0; i < shorter; i++) {
        int d = tolower((unsigned char)a->file[i]) - tolower((unsigned char)b->file[i]);
        if (d) return d;
    }
    if (a->clipLength != b->clipLength) return a->clipLength < b->clipLength ? -1 : 1;
    if (a->number != b->number) return a->number < b->number ? -1 : 1;   // 2 before 10
    return strcmp(a->file, b->file);
}

static bool is_art_file(const char* name) {
    static const char* const KINDS[] = {".png", ".gif", ".aseprite", ".ase", ".piskel"};
    if (name[0] == '.') return false;
    for (size_t i = 0; i < sizeof(KINDS) / sizeof(KINDS[0]); i++)
        if (has_extension(name, KINDS[i])) return true;
    return false;
}

static bool read_folder(OPXRawArt* raw, const char* path, int depth) {
    char packedJson[PATH_CAP];
    snprintf(packedJson, sizeof(packedJson), "%s/" OPX_ART_PACKED ".json", path);
    if (file_exists(packedJson)) return read_art(raw, packedJson, (OPXArtCut){0}, depth + 1);

    DIR* dir = opendir(path);
    FolderItem* items = NULL;
    int count = 0;
    bool ok = dir != NULL;
    for (struct dirent* e; ok && (e = readdir(dir));) {
        if (!is_art_file(e->d_name) || strlen(e->d_name) >= sizeof(items->file)) continue;
        FolderItem* grown = realloc(items, sizeof(FolderItem) * (size_t)(count + 1));
        if (!grown) { ok = false; break; }
        items = grown;
        FolderItem* it = &items[count++];
        snprintf(it->file, sizeof(it->file), "%s", e->d_name);
        size_t stem = stem_length(it->file);
        NameHint hint = name_hint(it->file, stem);
        it->number = -1;
        it->clipLength = hint.cellW || hint.strip ? hint.nameLength : numbered_name(it->file, stem, &it->number);
    }
    if (dir) closedir(dir);
    if (ok && count == 0) {
        fprintf(stderr, "[Opxium Art] %s: no pictures in this folder\n", raw->name);
        ok = false;
    }
    if (ok) qsort(items, (size_t)count, sizeof(FolderItem), compare_items);

    for (int i = 0; ok && i < count;) {
        // Files that differ only in their number are the frames of one clip
        const int clipsBefore = raw->clipCount, first = raw->frameCount;
        int k = i;
        do {
            char file[PATH_CAP + 256];
            snprintf(file, sizeof(file), "%s/%s", path, items[k].file);
            const int before = raw->frameCount;
            ok = read_art(raw, file, (OPXArtCut){0}, depth + 1);
            for (int f = before; ok && f < raw->frameCount; f++) {
                size_t size = strlen(items[k].file) + 1;
                raw->frames[f].file = malloc(size);
                if (raw->frames[f].file) memcpy(raw->frames[f].file, items[k].file, size);
                else ok = false;
            }
            k++;
        } while (ok && k < count && items[i].number >= 0 && items[k].number >= 0 && items[k].clipLength == items[i].clipLength &&
                 strncmp(items[k].file, items[i].file, items[i].clipLength) == 0);
        if (ok && raw->clipCount == clipsBefore && items[i].clipLength > 0)
            ok = opx_raw_add_clip(raw, items[i].file, items[i].clipLength, first, raw->frameCount - first, OPX_ART_FORWARD, false);
        i = k;
    }
    free(items);
    return ok;
}

// ── Choosing ──────────────────────────────────────────────────────────────────

static bool read_art(OPXRawArt* raw, const char* path, OPXArtCut cut, int depth) {
    struct stat st;
    const bool there = stat(path, &st) == 0;
    if (!there && !find_packed(path)) {
        fprintf(stderr, "[Opxium Art] %s not found\n", path);
        return false;
    }
    if (there && S_ISDIR(st.st_mode)) return depth == 0 && read_folder(raw, path, depth);

    const int firstClip = raw->clipCount, firstFrame = raw->frameCount;
    const int firstEvent = raw->eventCount, firstBox = raw->boxCount;
    bool ok = false;
    if (has_extension(path, ".png")) {
        char beside[PATH_CAP];
        cJSON* doc = NULL;
        snprintf(beside, sizeof(beside), "%.*s.json", (int)(strlen(path) - 4), path);
        if (cut.cellW <= 0 && file_exists(beside)) doc = open_sheet_json(beside);
        ok = doc ? read_sheet_json(raw, beside, path, doc) : read_png(raw, path, cut, depth > 0);
        cJSON_Delete(doc);
    } else if (has_extension(path, ".json")) {
        cJSON* doc = open_sheet_json(path);
        if (doc) ok = read_sheet_json(raw, path, NULL, doc);
        else fprintf(stderr, "[Opxium Art] %s is not a sprite sheet (needs \"frames\" and \"meta\")\n", raw->name);
        cJSON_Delete(doc);
    } else {
        size_t size = 0;
        unsigned char* data = read_file(path, &size);
        if (!data) fprintf(stderr, "[Opxium Art] Cannot read %s\n", path);
        else if (has_extension(path, ".aseprite") || has_extension(path, ".ase")) ok = opx_aseprite_read(raw, data, size);
        else if (has_extension(path, ".gif")) ok = read_gif(raw, data, size);
        else if (has_extension(path, ".piskel")) ok = read_piskel(raw, data);
        else fprintf(stderr, "[Opxium Art] %s: not a kind of picture Opxium reads (png, gif, aseprite, piskel, json)\n", raw->name);
        free(data);
    }
    // A file's clips, events and boxes count from its own first frame
    for (int i = firstClip; ok && i < raw->clipCount; i++) raw->clips[i].first += firstFrame;
    for (int i = firstEvent; ok && i < raw->eventCount; i++) raw->events[i].frame += firstFrame;
    for (int i = firstBox; ok && i < raw->boxCount; i++) raw->boxes[i].first += firstFrame;
    return ok;
}

bool opx_raw_read(OPXRawArt* raw, const char* path, OPXArtCut cut) { return read_art(raw, path, cut, 0); }

static bool load(OPXArt* art, const char* path, OPXArtCut cut, bool whole) {
    memset(art, 0, sizeof(*art));
    art->texture = OPX_INVALID_TEXTURE;
    OPXRawArt raw = {0};
    raw.name = path;
    raw.grid = whole;
    bool ok = read_art(&raw, path, cut, 0) && opx_raw_pack(&raw, art);
    opx_raw_free(&raw);
    art->whole = whole;
    return ok;
}

bool opx_art_load(OPXArt* art, const char* path, OPXArtCut cut)       { return load(art, path, cut, false); }
bool opx_art_load_whole(OPXArt* art, const char* path, OPXArtCut cut) { return load(art, path, cut, true); }
