#include "art_internal.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_FRAME_SECONDS 0.1f
#define SHORTEST_FRAME        0.001f

// ── Collecting and packing frames ─────────────────────────────────────────────

bool opx_raw_add_frame(OPXRawArt* raw, int w, int h, float seconds, unsigned char* rgba) {
    if (!rgba) return false;
    if (w <= 0 || h <= 0 || w > OPX_ART_MAX_SHEET || h > OPX_ART_MAX_SHEET || raw->frameCount >= OPX_ART_MAX_FRAMES) {
        fprintf(stderr, "[Opxium Art] %s: too big (at most %d frames of %d pixels)\n", raw->name,
                OPX_ART_MAX_FRAMES, OPX_ART_MAX_SHEET);
        free(rgba);
        return false;
    }
    if (raw->frameCount == raw->frameCap) {
        int cap = raw->frameCap ? raw->frameCap * 2 : 16;
        OPXRawFrame* grown = realloc(raw->frames, sizeof(OPXRawFrame) * (size_t)cap);
        if (!grown) { free(rgba); return false; }
        raw->frames = grown;
        raw->frameCap = cap;
    }
    raw->frames[raw->frameCount++] = (OPXRawFrame){w, h, seconds > 0.0f ? seconds : DEFAULT_FRAME_SECONDS, rgba, NULL};
    return true;
}

bool opx_raw_add_clip(OPXRawArt* raw, const char* name, size_t nameLength, int first, int count,
                      OPXArtDirection direction, bool once) {
    if (count < 1 || first < 0) return true;   // nothing to play
    if (raw->clipCount == raw->clipCap) {
        int cap = raw->clipCap ? raw->clipCap * 2 : 8;
        OPXArtClip* grown = realloc(raw->clips, sizeof(OPXArtClip) * (size_t)cap);
        if (!grown) return false;
        raw->clips = grown;
        raw->clipCap = cap;
    }
    OPXArtClip* clip = &raw->clips[raw->clipCount++];
    memset(clip, 0, sizeof(*clip));
    if (nameLength >= sizeof(clip->name)) nameLength = sizeof(clip->name) - 1;
    memcpy(clip->name, name, nameLength);
    clip->first     = first;
    clip->count     = count;
    clip->direction = direction;
    clip->once      = once;
    return true;
}

// Room for one more in a list that grows, or NULL
static void* one_more(void** list, int* count, int* cap, size_t size) {
    if (*count == *cap) {
        int bigger = *cap ? *cap * 2 : 8;
        void* grown = realloc(*list, size * (size_t)bigger);
        if (!grown) return NULL;
        *list = grown;
        *cap = bigger;
    }
    void* item = (char*)*list + (size_t)(*count)++ * size;
    memset(item, 0, size);
    return item;
}

static void copy_name(char* out, const char* name, size_t length) {   // `out` is OPX_ART_NAME_MAX of zeros
    memcpy(out, name, length < OPX_ART_NAME_MAX ? length : OPX_ART_NAME_MAX - 1);
}

bool opx_raw_add_event(OPXRawArt* raw, const char* name, size_t nameLength, int frame) {
    OPXArtEvent* e = one_more((void**)&raw->events, &raw->eventCount, &raw->eventCap, sizeof(*e));
    if (!e) return false;
    copy_name(e->name, name, nameLength);
    e->frame = frame;
    return true;
}

bool opx_raw_add_box(OPXRawArt* raw, const char* name, size_t nameLength, int first, int count, OPXRect rect) {
    OPXArtBox* b = one_more((void**)&raw->boxes, &raw->boxCount, &raw->boxCap, sizeof(*b));
    if (!b) return false;
    copy_name(b->name, name, nameLength);
    b->first = first;
    b->count = count;
    b->rect  = rect;
    return true;
}

void opx_raw_free(OPXRawArt* raw) {
    for (int i = 0; i < raw->frameCount; i++) {
        free(raw->frames[i].rgba);
        free(raw->frames[i].file);
    }
    free(raw->frames);
    free(raw->clips);
    free(raw->events);
    free(raw->boxes);
    raw->frames = NULL;
    raw->clips = NULL;
    raw->events = NULL;
    raw->boxes = NULL;
    raw->frameCount = raw->frameCap = raw->clipCount = raw->clipCap = 0;
    raw->eventCount = raw->eventCap = raw->boxCount = raw->boxCap = 0;
}

static void art_reset(OPXArt* art, const char* name) {
    memset(art, 0, sizeof(*art));
    art->texture = OPX_INVALID_TEXTURE;
    snprintf(art->name, sizeof(art->name), "%s", name ? name : "");
}

// ── Trimming ──────────────────────────────────────────────────────────────────

typedef struct { int x, y, w, h, frame; uint64_t hash; } Box;   // the part of a frame with something in it

static Box find_box(const OPXRawFrame* f, int frame) {
    int left = f->w, right = -1, top = f->h, bottom = -1;
    for (int y = 0; y < f->h; y++) {
        const unsigned char* row = f->rgba + (size_t)y * (size_t)f->w * 4;
        int x = 0;
        while (x < f->w && row[x * 4 + 3] == 0) x++;
        if (x == f->w) continue;
        int end = f->w - 1;
        while (row[end * 4 + 3] == 0) end--;
        if (x < left) left = x;
        if (end > right) right = end;
        if (top > y) top = y;
        bottom = y;
    }
    Box b = {0, 0, 0, 0, frame, 0};
    if (right < 0) return b;
    b = (Box){left, top, right - left + 1, bottom - top + 1, frame, 14695981039346656037u};
    for (int y = 0; y < b.h; y++) {
        const unsigned char* row = f->rgba + ((size_t)(top + y) * (size_t)f->w + (size_t)left) * 4;
        for (int i = 0; i < b.w * 4; i++) b.hash = (b.hash ^ row[i]) * 1099511628211u;
    }
    return b;
}

static const unsigned char* box_row(const OPXRawArt* raw, const Box* b, int y) {
    const OPXRawFrame* f = &raw->frames[b->frame];
    return f->rgba + ((size_t)(b->y + y) * (size_t)f->w + (size_t)b->x) * 4;
}

static bool same_picture(const OPXRawArt* raw, const Box* a, const Box* b) {
    if (a->hash != b->hash || a->w != b->w || a->h != b->h) return false;
    for (int y = 0; y < a->h; y++)
        if (memcmp(box_row(raw, a, y), box_row(raw, b, y), (size_t)a->w * 4) != 0) return false;
    return true;
}

static int tallest_first(const void* pa, const void* pb) {
    const Box* a = pa;
    const Box* b = pb;
    if (a->h != b->h) return a->h > b->h ? -1 : 1;
    if (a->w != b->w) return a->w > b->w ? -1 : 1;
    return (a->frame > b->frame) - (a->frame < b->frame);
}

// Puts the boxes along shelves in a picture `width` wide and returns how tall it gets. `frames`
// (by the box's frame) may be NULL to only measure.
static int shelve(const Box* boxes, int count, int width, OPXTrimmedFrame* frames, int* used) {
    int x = 0, y = 0, shelf = 0;
    *used = 0;
    for (int i = 0; i < count; i++) {
        const Box* b = &boxes[i];
        if (x > 0 && x + b->w > width) { x = 0; y += shelf + 1; shelf = 0; }
        if (shelf == 0) shelf = b->h;   // the first is the tallest
        if (frames) { frames[b->frame].x = x; frames[b->frame].y = y; }
        if (x + b->w > *used) *used = x + b->w;
        x += b->w + 1;                  // a see-through pixel between them
    }
    return y + shelf;
}

// Keeps only what is in the frames, each picture once. False if that is not worth it or there is no
// memory; the art is as it was then.
static bool pack_trimmed(const OPXRawArt* raw, OPXArt* art) {
    const int n = raw->frameCount;
    Box* boxes = malloc(sizeof(Box) * (size_t)n * 2);   // all of them, then one of each
    int* sameAs = malloc(sizeof(int) * (size_t)n);
    OPXTrimmedFrame* frames = calloc((size_t)n, sizeof(OPXTrimmedFrame));
    unsigned char* pixels = NULL;
    bool ok = boxes && sameAs && frames;

    int count = 0, widest = 1;
    double area = 0;
    for (int i = 0; ok && i < n; i++) {
        boxes[i] = find_box(&raw->frames[i], i);
        sameAs[i] = -1;
        if (boxes[i].w == 0) continue;
        Box* unique = boxes + n;
        for (int k = 0; k < count && sameAs[i] < 0; k++)
            if (same_picture(raw, &unique[k], &boxes[i])) sameAs[i] = unique[k].frame;
        if (sameAs[i] >= 0) continue;
        sameAs[i] = i;
        unique[count++] = boxes[i];
        if (boxes[i].w > widest) widest = boxes[i].w;
        area += (double)(boxes[i].w + 1) * (boxes[i].h + 1);
    }

    int imageW = 1, imageH = 1;
    if (ok && count > 0) {
        Box* unique = boxes + n;
        qsort(unique, (size_t)count, sizeof(Box), tallest_first);
        double best = 0;
        int bestW = 0;
        for (int i = 0; i < 24; i++) {   // a few widths round a square; the smallest picture wins
            int width = (int)(sqrt(area) * (0.7 + 0.05 * i)), used;
            if (width < widest) width = widest;
            if (width > OPX_ART_MAX_SHEET) width = OPX_ART_MAX_SHEET;
            int height = shelve(unique, count, width, NULL, &used);
            if (height <= OPX_ART_MAX_SHEET && (bestW == 0 || (double)used * height < best)) {
                best = (double)used * height;
                bestW = width;
            }
        }
        ok = bestW > 0;
        if (ok) imageH = shelve(unique, count, bestW, frames, &imageW);
    }
    // For less than a tenth a plain grid is simpler, unless that is too big to make
    ok = ok && ((double)imageW * imageH <= 0.9 * art->sheetW * art->sheetH ||
                art->sheetW > OPX_ART_MAX_SHEET || art->sheetH > OPX_ART_MAX_SHEET);
    if (ok) pixels = calloc((size_t)imageW * (size_t)imageH, 4);
    ok = ok && pixels;
    for (int i = 0; ok && i < count; i++) {
        const Box* b = &boxes[n + i];
        for (int y = 0; y < b->h; y++)
            memcpy(pixels + ((size_t)(frames[b->frame].y + y) * (size_t)imageW + (size_t)frames[b->frame].x) * 4,
                   box_row(raw, b, y), (size_t)b->w * 4);
    }
    for (int i = 0; ok && i < n; i++) {
        if (boxes[i].w == 0) continue;   // all see-through
        const OPXRawFrame* f = &raw->frames[i];
        frames[i].x    = frames[sameAs[i]].x;
        frames[i].y    = frames[sameAs[i]].y;
        frames[i].w    = boxes[i].w;
        frames[i].h    = boxes[i].h;
        frames[i].left = boxes[i].x + (art->frameW - f->w) / 2;
        frames[i].top  = boxes[i].y + (art->frameH - f->h);
    }
    free(boxes);
    free(sameAs);
    if (!ok) { free(frames); free(pixels); return false; }
    art->trimmed = frames;
    art->pixels  = pixels;
    art->imageW  = imageW;
    art->imageH  = imageH;
    return true;
}

const unsigned char* opx_art_pixel(const OPXArt* art, int frame, int x, int y) {
    if (!art->pixels || frame < 0 || frame >= art->frameCount || x < 0 || y < 0 || x >= art->frameW || y >= art->frameH) return NULL;
    if (art->trimmed) {
        const OPXTrimmedFrame* t = &art->trimmed[frame];
        x -= t->left;
        y -= t->top;
        if (x < 0 || y < 0 || x >= t->w || y >= t->h) return NULL;
        x += t->x;
        y += t->y;
    } else {
        OPXRect r = opx_sheet_frame(&art->sheet, frame);
        x += (int)r.x;
        y += (int)r.y;
    }
    return art->pixels + ((size_t)y * (size_t)art->imageW + (size_t)x) * 4;
}

// ── Packing ───────────────────────────────────────────────────────────────────

bool opx_raw_pack(OPXRawArt* raw, OPXArt* art) {
    art_reset(art, raw->name);
    if (raw->frameCount == 0) {
        fprintf(stderr, "[Opxium Art] %s: no frames in it\n", raw->name);
        return false;
    }
    for (int i = 0; i < raw->frameCount; i++) {
        if (raw->frames[i].w > art->frameW) art->frameW = raw->frames[i].w;
        if (raw->frames[i].h > art->frameH) art->frameH = raw->frames[i].h;
    }
    art->frameCount = raw->frameCount;

    // As square as it goes, with a see-through pixel between frames so none shows its neighbour
    const int gap = 1, cellW = art->frameW + gap, cellH = art->frameH + gap;
    int columns = (int)ceil(sqrt((double)art->frameCount * cellH / cellW));
    const int widest = (OPX_ART_MAX_SHEET + gap) / cellW;
    if (columns > widest) columns = widest;
    if (columns > art->frameCount) columns = art->frameCount;
    if (columns < 1) columns = 1;
    const int rows = (art->frameCount + columns - 1) / columns;
    art->sheetW = columns * cellW - gap;
    art->sheetH = rows * cellH - gap;
    art->sheet  = (OPXSpriteSheet){art->frameW, art->frameH, columns, rows, gap, 0};
    const bool trimmed = !raw->grid && pack_trimmed(raw, art);
    if (!trimmed && art->sheetH > OPX_ART_MAX_SHEET) {
        fprintf(stderr, "[Opxium Art] %s: %d frames of %dx%d do not fit in one picture\n", raw->name,
                art->frameCount, art->frameW, art->frameH);
        return false;
    }
    if (!trimmed) {
        art->imageW = art->sheetW;
        art->imageH = art->sheetH;
        art->pixels = calloc((size_t)art->sheetW * (size_t)art->sheetH, 4);
    }
    art->durations = malloc(sizeof(float) * (size_t)art->frameCount);
    if (!art->pixels || !art->durations) { opx_art_free(art); return false; }

    for (int i = 0; i < art->frameCount; i++) {
        const OPXRawFrame* f = &raw->frames[i];
        art->durations[i] = f->seconds;
        if (trimmed) continue;
        int x = (i % columns) * cellW + (art->frameW - f->w) / 2;
        int y = (i / columns) * cellH + (art->frameH - f->h);
        for (int row = 0; row < f->h; row++)
            memcpy(art->pixels + ((size_t)(y + row) * (size_t)art->sheetW + (size_t)x) * 4,
                   f->rgba + (size_t)row * (size_t)f->w * 4, (size_t)f->w * 4);
    }

    // Clips that run past the last frame are cut short
    int kept = 0;
    for (int i = 0; i < raw->clipCount; i++) {
        OPXArtClip clip = raw->clips[i];
        if (clip.first >= art->frameCount) continue;
        if (clip.count > art->frameCount - clip.first) clip.count = art->frameCount - clip.first;
        raw->clips[kept++] = clip;
    }
    art->clips = raw->clips;
    art->clipCount = kept;
    raw->clips = NULL;
    raw->clipCount = raw->clipCap = 0;

    kept = 0;
    for (int i = 0; i < raw->eventCount; i++)
        if (raw->events[i].frame >= 0 && raw->events[i].frame < art->frameCount) raw->events[kept++] = raw->events[i];
    art->events = raw->events;
    art->eventCount = kept;
    raw->events = NULL;
    raw->eventCount = raw->eventCap = 0;

    // A box is measured in its own frame, which may be smaller than the largest
    for (int i = 0; i < raw->boxCount; i++) {
        OPXArtBox* b = &raw->boxes[i];
        if (b->first < 0 || b->first >= raw->frameCount) continue;
        b->rect.x += (float)((art->frameW - raw->frames[b->first].w) / 2);
        b->rect.y += (float)(art->frameH - raw->frames[b->first].h);
    }
    art->boxes = raw->boxes;
    art->boxCount = raw->boxCount;
    raw->boxes = NULL;
    raw->boxCount = raw->boxCap = 0;
    return true;
}

void opx_art_free(OPXArt* art) {
    free(art->durations);
    free(art->clips);
    free(art->pixels);
    free(art->trimmed);
    free(art->events);
    free(art->boxes);
    art->trimmed = NULL;
    art->events = NULL;
    art->boxes = NULL;
    art->eventCount = art->boxCount = 0;
    art->durations = NULL;
    art->clips = NULL;
    art->pixels = NULL;
    art->frameCount = art->clipCount = 0;
}

// ── Pictures typed as text ────────────────────────────────────────────────────

bool opx_art_from_pixels(OPXArt* art, const char* name, const OPXPixelArt* source) {
    OPXRawArt raw = {0};
    raw.name = name ? name : "pixel art";
    raw.grid = true;   // small, and often tiles
    art_reset(art, raw.name);

    int rowCount = 0, width = 0;
    while (rowCount < OPX_PIXEL_MAX_ROWS && source->rows[rowCount]) {
        int length = (int)strlen(source->rows[rowCount++]);
        if (length > width) width = length;
    }
    if (rowCount == 0 || width == 0) {
        fprintf(stderr, "[Opxium Art] %s: no rows\n", raw.name);
        return false;
    }
    const int frameH = source->frameH > 0 ? source->frameH : rowCount;
    if (rowCount % frameH != 0)
        fprintf(stderr, "[Opxium Art] %s: %d rows is not a whole number of frames %d rows tall\n", raw.name, rowCount, frameH);

    bool ok = true, complained = false;
    for (int top = 0; ok && top < rowCount; top += frameH) {
        unsigned char* rgba = calloc((size_t)width * (size_t)frameH, 4);
        for (int y = 0; rgba && y < frameH && top + y < rowCount; y++) {
            const char* row = source->rows[top + y];
            for (int x = 0; row[x]; x++) {
                if (row[x] == '.' || row[x] == ' ') continue;
                int c = 0;
                while (c < OPX_PIXEL_MAX_COLORS && source->colors[c].symbol && source->colors[c].symbol != row[x]) c++;
                if (c == OPX_PIXEL_MAX_COLORS || !source->colors[c].symbol) {
                    if (!complained)
                        fprintf(stderr, "[Opxium Art] %s: row %d, column %d: '%c' has no colour\n", raw.name,
                                top + y + 1, x + 1, row[x]);
                    complained = true;
                    continue;
                }
                unsigned char* p = rgba + ((size_t)y * (size_t)width + (size_t)x) * 4;
                p[0] = (unsigned char)(source->colors[c].rgb >> 16);
                p[1] = (unsigned char)(source->colors[c].rgb >> 8);
                p[2] = (unsigned char)source->colors[c].rgb;
                p[3] = 255;
            }
        }
        ok = opx_raw_add_frame(&raw, width, frameH, 1.0f / (source->fps > 0.0f ? source->fps : 8.0f), rgba);
    }
    for (int i = 0; ok && i < OPX_PIXEL_MAX_CLIPS && source->clips[i].name; i++)
        ok = opx_raw_add_clip(&raw, source->clips[i].name, strlen(source->clips[i].name), source->clips[i].first,
                              source->clips[i].count, OPX_ART_FORWARD, false);
    ok = ok && opx_raw_pack(&raw, art);
    opx_raw_free(&raw);
    return ok;
}

// ── Clips ─────────────────────────────────────────────────────────────────────

static bool same_name(const char* a, const char* b) {
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; }
    return tolower((unsigned char)*a) == tolower((unsigned char)*b);
}

const OPXArtClip* opx_art_find_clip(const OPXArt* art, const char* name) {
    for (int i = 0; name && i < art->clipCount; i++)
        if (same_name(art->clips[i].name, name)) return &art->clips[i];
    return NULL;
}

bool opx_art_clip(OPXArt* art, const char* name, int first, int count, float fps) {
    if (!name || !*name || strlen(name) >= OPX_ART_NAME_MAX || first < 0 || count < 1 || first > art->frameCount - count) {
        fprintf(stderr, "[Opxium Art] %s: clip \"%s\" wants frames %d to %d, but there are %d (0 to %d)\n", art->name,
                name ? name : "", first, first + count - 1, art->frameCount, art->frameCount - 1);
        return false;
    }
    OPXArtClip* clip = (OPXArtClip*)opx_art_find_clip(art, name);
    if (!clip) {
        OPXArtClip* grown = realloc(art->clips, sizeof(OPXArtClip) * (size_t)(art->clipCount + 1));
        if (!grown) return false;
        art->clips = grown;
        clip = &art->clips[art->clipCount++];
    }
    memset(clip, 0, sizeof(*clip));
    snprintf(clip->name, sizeof(clip->name), "%s", name);
    clip->first = first;
    clip->count = count;
    clip->fromCode = true;
    clip->fps = fps;
    art->generation++;   // players look their clip up again
    return true;
}

bool opx_art_add_event(OPXArt* art, const char* name, int frame) {
    if (!name || !*name || strlen(name) >= OPX_ART_NAME_MAX || frame < 0 || frame >= art->frameCount) {
        fprintf(stderr, "[Opxium Art] %s: event \"%s\" wants frame %d, but there are %d (0 to %d)\n", art->name,
                name ? name : "", frame, art->frameCount, art->frameCount - 1);
        return false;
    }
    OPXArtEvent* grown = realloc(art->events, sizeof(*grown) * (size_t)(art->eventCount + 1));
    if (!grown) return false;
    art->events = grown;
    OPXArtEvent* e = &art->events[art->eventCount++];
    memset(e, 0, sizeof(*e));
    copy_name(e->name, name, strlen(name));
    e->frame = frame;
    e->fromCode = true;
    return true;
}

bool opx_art_add_box(OPXArt* art, const char* name, int first, int count, OPXRect rect) {
    if (!name || !*name || strlen(name) >= OPX_ART_NAME_MAX || first < 0 || count < 1 || first > art->frameCount - count) {
        fprintf(stderr, "[Opxium Art] %s: box \"%s\" wants frames %d to %d, but there are %d (0 to %d)\n", art->name,
                name ? name : "", first, first + count - 1, art->frameCount, art->frameCount - 1);
        return false;
    }
    OPXArtBox* grown = realloc(art->boxes, sizeof(*grown) * (size_t)(art->boxCount + 1));
    if (!grown) return false;
    art->boxes = grown;
    OPXArtBox* b = &art->boxes[art->boxCount++];
    memset(b, 0, sizeof(*b));
    copy_name(b->name, name, strlen(name));
    b->first = first;
    b->count = count;
    b->rect  = rect;
    b->fromCode = true;
    return true;
}

void opx_art_print(const OPXArt* art) {
    printf("%s: %d frame%s of %dx%d pixels\n", art->name, art->frameCount, art->frameCount == 1 ? "" : "s",
           art->frameW, art->frameH);
    for (int i = 0; i < art->clipCount; i++) {
        const OPXArtClip* c = &art->clips[i];
        float seconds = 0.0f;
        for (int f = 0; f < c->count; f++) seconds += c->fps > 0.0f ? 1.0f / c->fps : art->durations[c->first + f];
        static const char* const DIRECTIONS[] = {"", ", backwards", ", there and back"};
        printf("  %-16s frames %d to %d, %.2f s%s%s\n", c->name, c->first, c->first + c->count - 1, seconds,
               DIRECTIONS[c->direction], c->once ? ", once" : "");
    }
    if (art->clipCount == 0 && art->frameCount > 1) printf("  no named clips\n");
    for (int i = 0; i < art->eventCount; i++) printf("  event %-10s frame %d\n", art->events[i].name, art->events[i].frame);
    for (int i = 0; i < art->boxCount; i++) {
        const OPXArtBox* b = &art->boxes[i];
        printf("  box %-12s frames %d to %d, %gx%g at %g,%g\n", b->name, b->first, b->first + b->count - 1,
               (double)b->rect.w, (double)b->rect.h, (double)b->rect.x, (double)b->rect.y);
    }
}

// ── Playing ───────────────────────────────────────────────────────────────────

static void look_up_clip(OPXArtPlayer* p) {
    OPXArt* art = p->art;
    const OPXArtClip* clip = p->clip[0] ? opx_art_find_clip(art, p->clip) : NULL;
    if (p->clip[0] && !clip && !art->warned) {
        fprintf(stderr, "[Opxium Art] %s has no clip \"%s\". It has:", art->name, p->clip);
        for (int i = 0; i < art->clipCount; i++) fprintf(stderr, "%s %s", i ? "," : "", art->clips[i].name);
        fprintf(stderr, "%s\n", art->clipCount ? "" : " none; name some with opx_art_clip");
        art->warned = true;
    }
    p->first      = clip ? clip->first : 0;
    p->count      = clip ? clip->count : art->frameCount;
    p->fps        = clip ? clip->fps : 0.0f;
    p->direction  = clip ? clip->direction : OPX_ART_FORWARD;
    p->generation = art->generation;
}

static int clip_steps(const OPXArtPlayer* p) {
    return p->direction == OPX_ART_PINGPONG && p->count > 2 ? p->count * 2 - 2 : p->count;
}

static int frame_at(const OPXArtPlayer* p, int step) {
    if (p->count <= 0) return 0;
    if (step >= clip_steps(p)) step = clip_steps(p) - 1;
    if (p->direction == OPX_ART_REVERSE) return p->first + p->count - 1 - step;
    if (step >= p->count) return p->first + 2 * p->count - 2 - step;   // on the way back
    return p->first + step;
}

static void play(OPXArtPlayer* p, OPXArt* art, const char* clip, bool once) {
    if (!art) return;
    if (!clip) clip = "";
    const OPXArtClip* found = opx_art_find_clip(art, clip);
    once = once || (found && found->once);
    if (p->art == art && p->once == once && same_name(p->clip, clip)) return;
    memset(p, 0, sizeof(*p));
    p->art  = art;
    p->once = once;
    snprintf(p->clip, sizeof(p->clip), "%s", clip);
    look_up_clip(p);
}

void opx_art_play(OPXArtPlayer* player, OPXArt* art, const char* clip)      { play(player, art, clip, false); }
void opx_art_play_once(OPXArtPlayer* player, OPXArt* art, const char* clip) { play(player, art, clip, true); }

void opx_art_restart(OPXArtPlayer* player) {
    player->step = 0;
    player->time = 0.0f;
    player->finished = false;
    player->started = false;
    player->passedCount = 0;
}

static float natural_seconds(const OPXArtPlayer* p, int step) {
    if (p->fps > 0.0f) return fmaxf(1.0f / p->fps, SHORTEST_FRAME);
    int frame = frame_at(p, step);
    float s = frame < p->art->frameCount ? p->art->durations[frame] : DEFAULT_FRAME_SECONDS;
    return s > SHORTEST_FRAME ? s : SHORTEST_FRAME;
}

static float frame_seconds(const OPXArtPlayer* p, int step) {
    const float own = natural_seconds(p, step);
    const int at = frame_at(p, step) - p->first;
    for (int i = 0; i < p->stretchCount; i++) {
        const int first = p->stretch[i].first, end = first + p->stretch[i].count;
        if (at < first || at >= end) continue;
        float all = 0.0f;   // of the frames that are really in the clip, each once
        for (int s = 0; s < p->count; s++) {
            const int f = frame_at(p, s) - p->first;
            if (f >= first && f < end) all += natural_seconds(p, s);
        }
        const float seconds = all > 0.0f ? own * p->stretch[i].seconds / all : own;
        return seconds > SHORTEST_FRAME ? seconds : SHORTEST_FRAME;
    }
    return own;
}

void opx_art_stretch(OPXArtPlayer* p, int first, int count, float seconds) {
    if (first < 0 || count < 1 || !(seconds >= 0.0f)) return;
    int i = 0;
    while (i < p->stretchCount && !(p->stretch[i].first == first && p->stretch[i].count == count)) i++;
    if (i == OPX_ART_STRETCHES) {
        fprintf(stderr, "[Opxium Art] No more than %d parts of a clip can be stretched\n", OPX_ART_STRETCHES);
        return;
    }
    if (i == p->stretchCount) p->stretchCount++;
    p->stretch[i].first   = first;
    p->stretch[i].count   = count;
    p->stretch[i].seconds = seconds;
}

static void pass_events(OPXArtPlayer* p) {
    const int frame = opx_art_frame(p);
    for (int i = 0; i < p->art->eventCount; i++)
        if (p->art->events[i].frame == frame && p->passedCount < OPX_ART_EVENTS_KEPT) p->passed[p->passedCount++] = i;
}

int opx_art_events(const OPXArtPlayer* p, const char** names, int most) {
    int count = 0;
    for (int i = 0; p->art && i < p->passedCount; i++) {
        if (p->passed[i] >= p->art->eventCount) continue;   // the file was read again
        if (count < most) names[count] = p->art->events[p->passed[i]].name;
        count++;
    }
    return count;
}

bool opx_art_event(const OPXArtPlayer* p, const char* name) {
    for (int i = 0; p->art && name && i < p->passedCount; i++)
        if (p->passed[i] < p->art->eventCount && same_name(p->art->events[p->passed[i]].name, name)) return true;
    return false;
}

bool opx_art_passed(const OPXArtPlayer* p, const char* name) {
    if (!p->art || !name || !p->started) return false;
    for (int i = 0; i < p->art->eventCount; i++) {
        if (!same_name(p->art->events[i].name, name)) continue;
        for (int s = 0; s <= p->step && s < clip_steps(p); s++)
            if (frame_at(p, s) == p->art->events[i].frame) return true;
    }
    return false;
}

int opx_art_boxes(const OPXArtPlayer* p, const char* name, bool flipX, OPXRect* out, int most) {
    if (!p->art) return 0;
    const int frame = opx_art_frame(p);
    int count = 0;
    for (int i = 0; i < p->art->boxCount; i++) {
        const OPXArtBox* b = &p->art->boxes[i];
        if (frame < b->first || frame >= b->first + b->count || (name && !same_name(b->name, name))) continue;
        if (count < most) {
            OPXRect r = b->rect;
            r.x -= (float)p->art->frameW * 0.5f;
            r.y -= (float)p->art->frameH;
            if (flipX) r.x = -r.x - r.w;
            out[count] = r;
        }
        count++;
    }
    return count;
}

void opx_art_update(OPXArtPlayer* p, float dt) {
    p->passedCount = 0;
    if (!p->art || p->art->frameCount == 0) return;
    if (p->generation != p->art->generation) look_up_clip(p);
    if (p->finished || !(dt > 0.0f)) return;

    const int steps = clip_steps(p);
    if (p->step >= steps) p->step = steps - 1;   // the file was read again and has fewer frames
    if (!p->started) { p->started = true; pass_events(p); }
    p->time += dt;
    if (!p->once) {
        float round = 0.0f;
        for (int i = 0; i < steps; i++) round += frame_seconds(p, i);
        if (p->time > round) p->time = fmodf(p->time, round);   // whole rounds change nothing
    }
    while (p->time >= frame_seconds(p, p->step)) {
        if (p->once && p->step == steps - 1) {
            p->finished = true;
            p->time = 0.0f;
            return;
        }
        p->time -= frame_seconds(p, p->step);
        p->step = (p->step + 1) % steps;
        if (p->art->eventCount > 0) pass_events(p);
    }
}

int opx_art_frame(const OPXArtPlayer* p) {
    if (!p->art || p->art->frameCount == 0) return 0;
    int frame = frame_at(p, p->step);
    return frame < p->art->frameCount ? frame : p->art->frameCount - 1;
}

OPXSpriteDraw opx_art_sprite(const OPXArtPlayer* p, float x, float y, float scale) {
    if (!p->art) return opx_sprite(OPX_INVALID_TEXTURE, x, y);
    return opx_sprite_frame(p->art->texture, &p->art->sheet, opx_art_frame(p), x, y, scale);
}

// ── A character in layers ─────────────────────────────────────────────────────

static OPXArt* leader(const OPXOutfit* o) {
    for (int i = 0; i < OPX_OUTFIT_SLOTS; i++)
        if (o->slots[i].art) return o->slots[i].art;
    return NULL;
}

bool opx_outfit_wear(OPXOutfit* o, int slot, OPXArt* art, uint32_t rgb) {
    if (slot < 0 || slot >= OPX_OUTFIT_SLOTS) return false;
    o->slots[slot].art = art;
    o->slots[slot].rgb = rgb;
    OPXArt* first = leader(o);
    if (o->player.art != first) {   // the same clip and step of the art that sets the pace now
        o->player.art = first;
        if (first) {
            look_up_clip(&o->player);
            if (o->player.step >= clip_steps(&o->player)) opx_art_restart(&o->player);
        }
    }
    return true;
}

void opx_outfit_play(OPXOutfit* o, const char* clip)      { play(&o->player, leader(o), clip, false); }
void opx_outfit_play_once(OPXOutfit* o, const char* clip) { play(&o->player, leader(o), clip, true); }
void opx_outfit_update(OPXOutfit* o, float dt)            { opx_art_update(&o->player, dt); }

int opx_outfit_frame(const OPXOutfit* o, int slot) {
    if (slot < 0 || slot >= OPX_OUTFIT_SLOTS) return -1;
    const OPXArt* art = o->slots[slot].art;
    if (!art || art->frameCount == 0 || o->slots[slot].hidden) return -1;
    const int shown = opx_art_frame(&o->player);
    if (art == o->player.art) return shown;
    if (art->frameCount == 1) return 0;

    int first = 0, count = art->frameCount, at = shown;
    if (art->clipCount > 0 && o->player.clip[0]) {
        const OPXArtClip* clip = opx_art_find_clip(art, o->player.clip);
        if (!clip) return -1;
        first = clip->first;
        count = clip->count;
        at    = shown - o->player.first;   // how far into the clip, whichever way it plays
    }
    if (at >= count) at = count - 1;   // fewer frames: it stays on its last
    return first + (at > 0 ? at : 0);
}
