#include "art_internal.h"
#include <stb_image.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Reads .aseprite files. The format is described at
// https://github.com/aseprite/aseprite/blob/main/docs/ase-file-specs.md
//
// The file is a list of frames, each a list of chunks: layers, palettes, tags and cels. A cel is
// the picture one layer shows in one frame. Drawing the cels over each other gives the frame.
//
// Every read goes through a Reader that stops at the end of its part of the file, so a damaged
// file gives an error rather than a crash.

typedef struct { const unsigned char* at; const unsigned char* end; bool bad; } Reader;

static const unsigned char* take(Reader* r, size_t count) {
    if (r->bad || (size_t)(r->end - r->at) < count) { r->bad = true; return NULL; }
    const unsigned char* p = r->at;
    r->at += count;
    return p;
}
static unsigned read_byte(Reader* r)  { const unsigned char* p = take(r, 1); return p ? p[0] : 0; }
static unsigned read_word(Reader* r)  { const unsigned char* p = take(r, 2); return p ? p[0] | (unsigned)p[1] << 8 : 0; }
static int      read_short(Reader* r) { unsigned v = read_word(r); return v & 0x8000 ? (int)v - 0x10000 : (int)v; }
static uint32_t read_dword(Reader* r) {
    const unsigned char* p = take(r, 4);
    return p ? p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24 : 0;
}

typedef struct { bool visible, background; int opacity; } Layer;

typedef struct {
    int      layer, zIndex;
    int      x, y, w, h;
    int      opacity;
    unsigned char* rgba;   // NULL if it shows the same picture as another cel
    int      sameAs;       // index of that cel, or -1
} Cel;

typedef struct { int firstCel, celCount; float seconds; } Frame;
typedef struct { int from, to; } Tag;

typedef struct {
    int      w, h, bytesPerPixel, transparentIndex;
    unsigned char palette[256][4];
    bool     newPalette;
    Layer*   layers;  int layerCount, layerCap;
    Cel*     cels;    int celCount, celCap;
    Frame*   frames;  int frameCount;
    Tag*     tags;    int tagCount, tagsNoted;   // noted: whose user data has been read
    bool     sawTilemap, sawBlend;
    bool     groupVisible[64];   // is the group at this depth, and everything above it, shown?
} Sprite;

static bool grow(void** list, int count, int* cap, size_t size) {
    if (count < *cap) return true;
    int bigger = *cap ? *cap * 2 : 16;
    void* p = realloc(*list, size * (size_t)bigger);
    if (!p) return false;
    *list = p;
    *cap = bigger;
    return true;
}

static bool read_layer(Sprite* s, Reader* r, bool opacityValid) {
    unsigned flags = read_word(r), type = read_word(r), depth = read_word(r);
    read_word(r); read_word(r);
    unsigned blend = read_word(r), opacity = read_byte(r);
    if (r->bad || !grow((void**)&s->layers, s->layerCount, &s->layerCap, sizeof(Layer))) return false;

    if (depth > 62) depth = 62;
    bool visible = (flags & 1) && s->groupVisible[depth];
    s->groupVisible[depth + 1] = visible;
    if (flags & 64) visible = false;   // a reference layer is for tracing, not for showing
    if (type == 2 && visible) s->sawTilemap = true;
    if (type == 0 && visible && blend != 0) s->sawBlend = true;
    s->layers[s->layerCount++] = (Layer){visible && type == 0, (flags & 8) != 0, opacityValid ? (int)opacity : 255};
    return true;
}

static void read_old_palette(Sprite* s, Reader* r, int scale) {
    unsigned packets = read_word(r), index = 0;
    for (unsigned i = 0; i < packets && !r->bad; i++) {
        index += read_byte(r);
        unsigned count = read_byte(r);
        if (count == 0) count = 256;
        for (unsigned c = 0; c < count; c++, index++) {
            const unsigned char* p = take(r, 3);
            if (!p) return;
            if (index > 255 || s->newPalette) continue;
            for (int k = 0; k < 3; k++) s->palette[index][k] = (unsigned char)(p[k] * scale > 255 ? 255 : p[k] * scale);
            s->palette[index][3] = 255;
        }
    }
}

static void read_palette(Sprite* s, Reader* r) {
    read_dword(r);
    uint32_t first = read_dword(r), last = read_dword(r);
    take(r, 8);
    s->newPalette = true;
    for (uint32_t i = first; i <= last && !r->bad; i++) {
        unsigned flags = read_word(r);
        const unsigned char* p = take(r, 4);
        if (p && i < 256) memcpy(s->palette[i], p, 4);
        if (flags & 1) take(r, read_word(r));
        if (i == UINT32_MAX) break;
    }
}

static unsigned char* to_rgba(const Sprite* s, const unsigned char* from, size_t count, bool background) {
    unsigned char* rgba = malloc(count * 4);
    if (!rgba) return NULL;
    for (size_t i = 0; i < count; i++) {
        unsigned char* p = rgba + i * 4;
        if (s->bytesPerPixel == 4) {
            memcpy(p, from + i * 4, 4);
        } else if (s->bytesPerPixel == 2) {
            p[0] = p[1] = p[2] = from[i * 2];
            p[3] = from[i * 2 + 1];
        } else {
            memcpy(p, s->palette[from[i]], 4);
            if (from[i] == s->transparentIndex && !background) p[3] = 0;
        }
    }
    return rgba;
}

static bool read_cel(Sprite* s, Reader* r, int frame) {
    Cel cel = {0};
    cel.sameAs = -1;
    cel.layer  = (int)read_word(r);
    cel.x = read_short(r);
    cel.y = read_short(r);
    cel.opacity = (int)read_byte(r);
    unsigned type = read_word(r);
    cel.zIndex = read_short(r);
    take(r, 5);
    if (r->bad || cel.layer >= s->layerCount) return false;

    if (type == 1) {   // the same picture as this layer had in an earlier frame
        int other = (int)read_word(r);
        if (r->bad || other >= frame) return false;
        for (int i = 0; i < s->frames[other].celCount; i++) {
            int index = s->frames[other].firstCel + i;
            if (s->cels[index].layer == cel.layer) cel.sameAs = s->cels[index].sameAs >= 0 ? s->cels[index].sameAs : index;
        }
        if (cel.sameAs < 0) return true;
    } else if (type == 0 || type == 2) {
        cel.w = (int)read_word(r);
        cel.h = (int)read_word(r);
        if (r->bad || cel.w < 1 || cel.h < 1 || cel.w > OPX_ART_MAX_SHEET || cel.h > OPX_ART_MAX_SHEET) return false;
        size_t count = (size_t)cel.w * (size_t)cel.h, bytes = count * (size_t)s->bytesPerPixel;
        const bool background = s->layers[cel.layer].background;
        if (type == 0) {
            const unsigned char* raw = take(r, bytes);
            if (!raw) return false;
            cel.rgba = to_rgba(s, raw, count, background);
        } else {
            if (bytes > INT32_MAX || r->end - r->at > INT32_MAX) return false;
            unsigned char* raw = malloc(bytes);
            if (raw && stbi_zlib_decode_buffer((char*)raw, (int)bytes, (const char*)r->at, (int)(r->end - r->at)) == (int)bytes)
                cel.rgba = to_rgba(s, raw, count, background);
            free(raw);
        }
        if (!cel.rgba) return false;
    } else {
        return true;   // a tilemap cel; its layer is not drawn
    }
    if (!grow((void**)&s->cels, s->celCount, &s->celCap, sizeof(Cel))) { free(cel.rgba); return false; }
    s->cels[s->celCount++] = cel;
    s->frames[frame].celCount++;
    return true;
}

static bool read_tags(OPXRawArt* raw, Sprite* s, Reader* r) {
    unsigned count = read_word(r);
    take(r, 8);
    free(s->tags);
    s->tags = calloc(count ? count : 1, sizeof(Tag));
    s->tagCount = s->tagsNoted = 0;
    if (!s->tags) return false;
    for (unsigned i = 0; i < count; i++) {
        int from = (int)read_word(r), to = (int)read_word(r);
        unsigned direction = read_byte(r), repeat = read_word(r);
        take(r, 6 + 3 + 1);
        unsigned length = read_word(r);
        const unsigned char* name = take(r, length);
        if (r->bad) return false;
        s->tags[s->tagCount++] = (Tag){from, to};
        if (!opx_raw_add_clip(raw, (const char*)name, length, from, to - from + 1,
                              direction == 1 ? OPX_ART_REVERSE : direction >= 2 ? OPX_ART_PINGPONG : OPX_ART_FORWARD,
                              repeat == 1))
            return false;
    }
    return true;
}

// Words an artist wrote on a cel or a tag are events: "hit" is on the first frame, "step:2,6" on
// the second and the sixth, counted from 1
static bool read_events(OPXRawArt* raw, Reader* r, int from, int to) {
    if (!(read_dword(r) & 1)) return true;   // no text
    unsigned length = read_word(r);
    const char* at = (const char*)take(r, length);
    if (!at) return false;
    const char* end = at + length;
    while (at < end) {
        if (*at == '\0' || *at == ' ' || *at == '\t' || *at == '\r' || *at == '\n' || *at == ';' || *at == ',') { at++; continue; }
        const char* name = at;
        while (at < end && !strchr(" \t\r\n;,:", *at)) at++;
        const size_t nameLength = (size_t)(at - name);
        if (at == end || *at != ':') {
            if (nameLength && !opx_raw_add_event(raw, name, nameLength, from)) return false;
            continue;
        }
        do {   // a list of numbers
            at++;
            int number = 0;
            while (at < end && *at >= '0' && *at <= '9') { if (number < 100000) number = number * 10 + (*at - '0'); at++; }
            if (nameLength && number >= 1 && number <= to - from + 1 &&
                !opx_raw_add_event(raw, name, nameLength, from + number - 1)) return false;
        } while (at < end && *at == ',');
        while (at < end && !strchr(" \t\r\n;", *at)) at++;   // anything else in this word
    }
    return true;
}

// A slice has a place from each of its keys to the next; those are boxes
static bool read_slice(OPXRawArt* raw, const Sprite* s, Reader* r) {
    uint32_t keys = read_dword(r), flags = read_dword(r);
    read_dword(r);
    unsigned length = read_word(r);
    const char* name = (const char*)take(r, length);
    OPXRect last = {0};
    int from = -1;
    for (uint32_t k = 0; k < keys && !r->bad; k++) {
        uint32_t frame = read_dword(r);
        int32_t x = (int32_t)read_dword(r), y = (int32_t)read_dword(r);
        uint32_t w = read_dword(r), h = read_dword(r);
        if (flags & 1) take(r, 16);
        if (flags & 2) take(r, 8);
        if (r->bad || frame >= (uint32_t)s->frameCount) break;
        if (from >= 0 && (int)frame > from && last.w > 0 && last.h > 0 &&
            !opx_raw_add_box(raw, name, length, from, (int)frame - from, last)) return false;
        from = (int)frame;
        last = (OPXRect){(float)x, (float)y, (float)w, (float)h};
    }
    if (r->bad) return false;
    return from < 0 || last.w <= 0 || last.h <= 0 || opx_raw_add_box(raw, name, length, from, s->frameCount - from, last);
}

// Puts a cel over what is already there, the usual "source over destination" way
static void draw_cel(const Sprite* s, const Cel* cel, unsigned char* canvas) {
    const Cel* from = cel->sameAs >= 0 ? &s->cels[cel->sameAs] : cel;
    const Layer* layer = &s->layers[cel->layer];
    const int opacity = cel->opacity * layer->opacity / 255;
    for (int y = 0; y < from->h; y++) {
        int cy = cel->y + y;
        if (cy < 0 || cy >= s->h) continue;
        for (int x = 0; x < from->w; x++) {
            int cx = cel->x + x;
            if (cx < 0 || cx >= s->w) continue;
            const unsigned char* a = from->rgba + ((size_t)y * (size_t)from->w + (size_t)x) * 4;
            unsigned char* b = canvas + ((size_t)cy * (size_t)s->w + (size_t)cx) * 4;
            int sa = (a[3] * opacity + 127) / 255;
            if (sa == 0) continue;
            int out = sa + b[3] * (255 - sa) / 255;
            for (int k = 0; k < 3; k++)
                b[k] = (unsigned char)((a[k] * sa + b[k] * b[3] * (255 - sa) / 255 + out / 2) / out);
            b[3] = (unsigned char)out;
        }
    }
}

static bool draws_before(const Cel* a, const Cel* b) {
    int oa = a->layer + a->zIndex, ob = b->layer + b->zIndex;
    return oa != ob ? oa < ob : a->zIndex < b->zIndex;
}

static bool flatten(OPXRawArt* raw, Sprite* s, const Frame* f) {
    unsigned char* canvas = calloc((size_t)s->w * (size_t)s->h, 4);
    if (!canvas) return false;
    Cel* cels = s->cels + f->firstCel;

    // Few cels, nearly in order already, and nothing points at them any more: an insertion sort
    // on a list of indexes
    int* order = malloc(sizeof(int) * (size_t)(f->celCount ? f->celCount : 1));
    if (!order) { free(canvas); return false; }
    for (int i = 0; i < f->celCount; i++) {
        int k = i;
        while (k > 0 && draws_before(&cels[i], &cels[order[k - 1]])) { order[k] = order[k - 1]; k--; }
        order[k] = i;
    }
    for (int i = 0; i < f->celCount; i++)
        if (s->layers[cels[order[i]].layer].visible) draw_cel(s, &cels[order[i]], canvas);
    free(order);
    return opx_raw_add_frame(raw, s->w, s->h, f->seconds, canvas);
}

static bool read_sprite(OPXRawArt* raw, Sprite* s, Reader* r) {
    read_dword(r);
    unsigned magic = read_word(r);
    s->frameCount = (int)read_word(r);
    s->w = (int)read_word(r);
    s->h = (int)read_word(r);
    unsigned bits = read_word(r);
    uint32_t flags = read_dword(r);
    float speed = (float)read_word(r) / 1000.0f;
    read_dword(r); read_dword(r);
    s->transparentIndex = (int)read_byte(r);
    take(r, 128 - 29);
    if (r->bad || magic != 0xA5E0 || s->frameCount < 1 || s->frameCount > OPX_ART_MAX_FRAMES || s->w < 1 || s->h < 1 ||
        s->w > OPX_ART_MAX_SHEET || s->h > OPX_ART_MAX_SHEET || (bits != 8 && bits != 16 && bits != 32))
        return false;
    if ((double)s->frameCount * s->w * s->h > (double)OPX_ART_MAX_SHEET * OPX_ART_MAX_SHEET) return false;   // could not be packed
    s->bytesPerPixel = (int)bits / 8;
    s->groupVisible[0] = true;

    s->frames = calloc((size_t)s->frameCount, sizeof(Frame));
    if (!s->frames) return false;

    for (int f = 0; f < s->frameCount; f++) {
        uint32_t frameBytes = read_dword(r);
        if (frameBytes < 16) return false;
        const unsigned char* body = take(r, frameBytes - 4);
        if (!body) return false;
        Reader fr = {body, body + frameBytes - 4, false};
        if (read_word(&fr) != 0xF1FA) return false;
        uint32_t chunks = read_word(&fr);
        unsigned ms = read_word(&fr);
        take(&fr, 2);
        uint32_t more = read_dword(&fr);
        if (more) chunks = more;
        s->frames[f].firstCel = s->celCount;
        s->frames[f].seconds  = ms ? (float)ms / 1000.0f : speed;

        unsigned noted = 0;   // what the next user data chunk is about
        for (uint32_t c = 0; c < chunks; c++) {
            uint32_t chunkBytes = read_dword(&fr);
            if (chunkBytes < 6) return false;
            const unsigned char* data = take(&fr, chunkBytes - 4);
            if (!data) return false;
            Reader cr = {data, data + chunkBytes - 4, false};
            bool ok = true;
            const unsigned kind = read_word(&cr);
            switch (kind) {
                case 0x0004: read_old_palette(s, &cr, 1); break;
                case 0x0011: read_old_palette(s, &cr, 4); break;
                case 0x2004: ok = read_layer(s, &cr, (flags & 1) != 0); break;
                case 0x2005: ok = read_cel(s, &cr, f); break;
                case 0x2018: ok = read_tags(raw, s, &cr); break;
                case 0x2019: read_palette(s, &cr); break;
                case 0x2020:
                    if (noted == 0x2005) ok = read_events(raw, &cr, f, f);
                    else if (noted == 0x2018 && s->tagsNoted < s->tagCount) {   // one for each tag, in order
                        const Tag t = s->tags[s->tagsNoted++];
                        ok = read_events(raw, &cr, t.from, t.to);
                    }
                    break;
                case 0x2022: ok = read_slice(raw, s, &cr); break;
                default: break;   // colour profiles and such: nothing a game needs
            }
            if (kind != 0x2020) noted = kind;
            else if (noted != 0x2018) noted = 0;
            if (!ok) return false;
        }
    }
    for (int f = 0; f < s->frameCount; f++)
        if (!flatten(raw, s, &s->frames[f])) return false;
    if (s->sawTilemap)
        fprintf(stderr, "[Opxium Art] %s: tilemap layers are skipped; in Aseprite use Layer > Convert To > Layer\n", raw->name);
    if (s->sawBlend)
        fprintf(stderr, "[Opxium Art] %s: layer blend modes are drawn as Normal; flatten those layers to keep the look\n", raw->name);
    return true;
}

bool opx_aseprite_read(OPXRawArt* raw, const unsigned char* data, size_t size) {
    Sprite s = {0};
    Reader r = {data, data + size, false};
    bool ok = read_sprite(raw, &s, &r);
    if (!ok) fprintf(stderr, "[Opxium Art] %s: not an Aseprite file, or it is damaged\n", raw->name);
    for (int i = 0; i < s.celCount; i++) free(s.cels[i].rgba);
    free(s.cels);
    free(s.layers);
    free(s.frames);
    free(s.tags);
    return ok;
}
