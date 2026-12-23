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
    raw->frames[raw->frameCount++] = (OPXRawFrame){w, h, seconds > 0.0f ? seconds : DEFAULT_FRAME_SECONDS, rgba};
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

void opx_raw_free(OPXRawArt* raw) {
    for (int i = 0; i < raw->frameCount; i++) free(raw->frames[i].rgba);
    free(raw->frames);
    free(raw->clips);
    raw->frames = NULL;
    raw->clips = NULL;
    raw->frameCount = raw->frameCap = raw->clipCount = raw->clipCap = 0;
}

static void art_reset(OPXArt* art, const char* name) {
    memset(art, 0, sizeof(*art));
    art->texture = OPX_INVALID_TEXTURE;
    snprintf(art->name, sizeof(art->name), "%s", name ? name : "");
}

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
    if (art->sheetH > OPX_ART_MAX_SHEET) {
        fprintf(stderr, "[Opxium Art] %s: %d frames of %dx%d do not fit in one picture\n", raw->name,
                art->frameCount, art->frameW, art->frameH);
        return false;
    }
    art->sheet = (OPXSpriteSheet){art->frameW, art->frameH, columns, rows, gap, 0};

    art->pixels    = calloc((size_t)art->sheetW * (size_t)art->sheetH, 4);
    art->durations = malloc(sizeof(float) * (size_t)art->frameCount);
    if (!art->pixels || !art->durations) { opx_art_free(art); return false; }

    for (int i = 0; i < art->frameCount; i++) {
        const OPXRawFrame* f = &raw->frames[i];
        art->durations[i] = f->seconds;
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
    return true;
}

void opx_art_free(OPXArt* art) {
    free(art->durations);
    free(art->clips);
    free(art->pixels);
    art->durations = NULL;
    art->clips = NULL;
    art->pixels = NULL;
    art->frameCount = art->clipCount = 0;
}

// ── Pictures typed as text ────────────────────────────────────────────────────

bool opx_art_from_pixels(OPXArt* art, const char* name, const OPXPixelArt* source) {
    OPXRawArt raw = {0};
    raw.name = name ? name : "pixel art";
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
}

static float frame_seconds(const OPXArtPlayer* p, int step) {
    if (p->fps > 0.0f) return fmaxf(1.0f / p->fps, SHORTEST_FRAME);
    int frame = frame_at(p, step);
    float s = frame < p->art->frameCount ? p->art->durations[frame] : DEFAULT_FRAME_SECONDS;
    return s > SHORTEST_FRAME ? s : SHORTEST_FRAME;
}

void opx_art_update(OPXArtPlayer* p, float dt) {
    if (!p->art || p->art->frameCount == 0) return;
    if (p->generation != p->art->generation) look_up_clip(p);
    if (p->finished || !(dt > 0.0f)) return;

    const int steps = clip_steps(p);
    if (p->step >= steps) p->step = steps - 1;   // the file was read again and has fewer frames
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
