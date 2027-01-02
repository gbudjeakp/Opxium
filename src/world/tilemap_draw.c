#include "opxium/tilemap_draw.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

OPXTileDrawOptions opx_tile_draw_options(void) {
    OPXTileDrawOptions o = {0};
    o.skipId    = -1;
    o.raisedLayer = -1;
    o.sideShade = 150;
    o.heightShade = 14;
    o.layer     = OPX_LAYER_GROUND;
    return o;
}

// ── The highest tile ──────────────────────────────────────────────────────────
// Looking at every tile of a big map each frame costs more than drawing what is on screen, so the
// answer is kept for each map and looked for again every so often. A tile raised higher than any
// before is noticed at once when its chunk is drawn (see note_height).

#define HEIGHT_MAPS  8
#define HEIGHT_AGAIN 30   // frames

static struct {
    const OPXTile* tiles;
    int            width, height;
    int            highest;
    int            age;
} heights[HEIGHT_MAPS];
static int heightsNext;

static int scan_highest(const OPXTilemap* map) {
    int highest = 0;
    for (int i = 0; i < map->width * map->height; i++)
        if (map->tiles[i].height > highest) highest = map->tiles[i].height;
    return highest;
}

static int find_heights(const OPXTilemap* map) {
    for (int i = 0; i < HEIGHT_MAPS; i++)
        if (heights[i].tiles == map->tiles && heights[i].width == map->width && heights[i].height == map->height) return i;
    return -1;
}

// age: counts one use, so a map drawn every frame is looked at again every HEIGHT_AGAIN frames
static int highest_tile(const OPXTilemap* map, bool age) {
    int i = find_heights(map);
    if (i < 0) {
        i = heightsNext;
        heightsNext = (heightsNext + 1) % HEIGHT_MAPS;
        heights[i].tiles = map->tiles;
        heights[i].width = map->width;
        heights[i].height = map->height;
        heights[i].highest = scan_highest(map);
        heights[i].age = 0;
    } else if (age && ++heights[i].age >= HEIGHT_AGAIN) {
        heights[i].highest = scan_highest(map);
        heights[i].age = 0;
    }
    return heights[i].highest;
}

static void note_height(const OPXTilemap* map, int h) {
    int i = find_heights(map);
    if (i >= 0 && h > heights[i].highest) heights[i].highest = h;
}

// ── What is on screen ─────────────────────────────────────────────────────────

void opx_tilemap_visible_range(const OPXTilemap* map, const OPXCamera* cam,
                               int* minX, int* minY, int* maxX, int* maxY) {
    int maxH = cam->projection == OPX_PROJ_FLAT || !map->tiles ? 0 : highest_tile(map, false);
    float lift = (float)maxH * cam->heightScale;

    // Bounding box of the four screen corners in world space, widened for raised tiles
    Vec2 corners[4] = {
        opx_camera_screen_to_world(cam, vec2(0, 0), 0),
        opx_camera_screen_to_world(cam, vec2(cam->viewW, 0), 0),
        opx_camera_screen_to_world(cam, vec2(0, cam->viewH + lift * cam->zoom), 0),
        opx_camera_screen_to_world(cam, vec2(cam->viewW, cam->viewH + lift * cam->zoom), 0),
    };
    float x0 = corners[0].x, x1 = corners[0].x, y0 = corners[0].y, y1 = corners[0].y;
    for (int i = 1; i < 4; i++) {
        x0 = fminf(x0, corners[i].x); x1 = fmaxf(x1, corners[i].x);
        y0 = fminf(y0, corners[i].y); y1 = fmaxf(y1, corners[i].y);
    }

    float ts = map->tileSize;
    int pad = cam->projection == OPX_PROJ_ISO ? 2 : 1;
    *minX = (int)floorf(x0 / ts) - pad;
    *minY = (int)floorf(y0 / ts) - pad;
    *maxX = (int)floorf(x1 / ts) + pad;
    *maxY = (int)floorf(y1 / ts) + pad;
    if (*minX < 0) *minX = 0;
    if (*minY < 0) *minY = 0;
    if (*maxX > map->width - 1) *maxX = map->width - 1;
    if (*maxY > map->height - 1) *maxY = map->height - 1;
}

static int height_at(const OPXTilemap* map, int x, int y) {
    const OPXTile* t = opx_tilemap_at(map, x, y);
    return t ? t->height : 0;
}

static const OPXTileEffect* effect_of(const OPXTileset* ts, int id) {
    for (int i = 0; i < ts->effectCount; i++)
        if (ts->effects[i].id == id) return &ts->effects[i];
    return NULL;
}

static uint8_t top_shade(const OPXTileDrawOptions* opt, int highest, int h) {
    int top = 255 - (int)opt->heightShade * (highest - h);
    return (uint8_t)(top < 140 ? 140 : top);
}

// ── Every tile a sprite ───────────────────────────────────────────────────────
// For isometric maps, and for tiles that sort together with characters

// One tile image at the given height level. `shade` darkens it for cliff faces.
// `half`: 0 the whole image, -1 or 1 its left or right half (the two sides of an isometric block)
static void draw_one(OPXSpriteRenderer* r, const OPXTilemap* map, const OPXTileset* ts,
                     const OPXCamera* cam, int x, int y, float level, int frame, uint8_t shade,
                     int layer, int half, uint8_t alpha) {
    OPXSpriteDraw s = opx_sprite(ts->texture, 0, 0);
    const OPXTileEffect* e = effect_of(ts, frame);
    if (e) {
        s.shader = e->shader;
        if (e->frames > 1) {
            int moved = frame + (int)fmodf(r->time * e->fps, (float)e->frames);
            if (moved < opx_sheet_frame_count(&ts->sheet)) frame = moved;
        }
    }
    s.src   = opx_sheet_frame(&ts->sheet, frame);
    s.layer = layer;
    // Same depth scale as objects (see opx_camera_depth) so both can share a layer
    s.depth = opx_camera_depth(cam, vec3(x * map->tileSize, y * map->tileSize, level));
    if (cam->projection == OPX_PROJ_ISO) s.depth = (float)(x + y) + level * 0.001f;   // see iso_depth_on in camera.c
    s.color[0] = s.color[1] = s.color[2] = shade;
    s.color[3] = alpha;

    if (cam->projection == OPX_PROJ_ISO) {
        // Anchor the bottom middle of the image on the bottom point of the tile's diamond
        Vec2 centre = opx_camera_world_to_screen(
            cam, vec3((x + 0.5f) * map->tileSize, (y + 0.5f) * map->tileSize, level));
        float w = cam->isoTileW * cam->zoom;
        s.pos    = vec2(roundf(centre.x), roundf(centre.y + cam->isoTileH * 0.5f * cam->zoom));
        s.size   = vec2(w, ts->sheet.cellH * (cam->isoTileW / (float)ts->sheet.cellW) * cam->zoom);
        s.origin = vec2(0.5f, 1.0f);
        if (half) {
            s.src.w  *= 0.5f;
            s.size.x  = ceilf(s.size.x * 0.5f);   // whole pixels, so that no line shows between two blocks
            if (half > 0) s.src.x += s.src.w;
            s.origin.x = half > 0 ? 0.0f : 1.0f;
        }
    } else {
        // Snap both edges to whole pixels so neighbouring tiles never leave hairline gaps
        Vec2 a = opx_camera_world_to_screen(cam, vec3(x * map->tileSize, y * map->tileSize, level));
        Vec2 b = opx_camera_world_to_screen(cam, vec3((x + 1) * map->tileSize, (y + 1) * map->tileSize, level));
        float x0 = roundf(a.x), y0 = roundf(a.y);
        s.pos    = vec2(x0, y0);
        s.size   = vec2(roundf(b.x) - x0, roundf(b.y) - y0);
        s.origin = vec2(0, 0);
    }
    opx_sprite_draw(r, &s);
}

// Whether this raised tile is in front of someone who should stay in sight
static bool in_the_way(const OPXTilemap* map, const OPXCamera* cam, const OPXTileDrawOptions* opt, int x, int y, int h) {
    for (int i = 0; i < opt->seenCount; i++) {
        const Vec3 who = opt->seen[i];
        const float wx = who.x / map->tileSize, wy = who.y / map->tileSize;
        if ((float)h <= who.z + 0.5f || (float)(x + y) < floorf(wx) + floorf(wy) + 0.5f) continue;
        const Vec2 feet = opx_camera_world_to_screen(cam, who);
        const Vec2 top = opx_camera_world_to_screen(cam, vec3(((float)x + 0.5f) * map->tileSize, ((float)y + 0.5f) * map->tileSize, (float)h));
        const float w = cam->isoTileW * cam->zoom, d = cam->isoTileH * cam->zoom;
        const float bottom = top.y + (float)h * cam->heightScale * cam->zoom;
        // About as tall as a tile is wide
        if (fabsf(top.x - feet.x) < w * 0.75f && top.y - d < feet.y && bottom + d * 0.5f > feet.y - w) return true;
    }
    return false;
}

static void draw_iso_sides(OPXSpriteRenderer* r, const OPXTilemap* map, const OPXTileset* ts, const OPXCamera* cam,
                           const OPXTileDrawOptions* opt, int x, int y, int h, int frame, int layer) {
    const int left = height_at(map, x, y + 1), right = height_at(map, x + 1, y);
    const uint8_t dark = (uint8_t)(opt->sideShade * 3 / 4);
    // A side is the picture again and again, a little higher each time. A plain diamond is only two of its
    // pixels high at the corners, so a step a little smaller leaves no gaps; a picture of a whole block
    // covers as much as it has of a side. Never more than 8 to a level.
    const float pixel = cam->isoTileW / (float)ts->sheet.cellW;
    const float side  = (float)ts->sheet.cellH * pixel - cam->isoTileH;
    const int parts = (int)opx_clamp(ceilf(cam->heightScale / fmaxf(1.6f * pixel, side) - 0.01f), 1, 8);
    for (int lvl = left < right ? left : right; lvl < h; lvl++)
        for (int part = 0; part < parts; part++) {
            const float at = (float)lvl + (float)part / (float)parts;
            if (lvl >= left) draw_one(r, map, ts, cam, x, y, at, frame, opt->sideShade, layer, -1, 255);
            if (lvl >= right) draw_one(r, map, ts, cam, x, y, at, frame, dark, layer, 1, 255);
        }
}

static void draw_tile_sprites(OPXSpriteRenderer* r, const OPXTilemap* map, const OPXTileset* tileset,
                              const OPXCamera* cam, const OPXTileDrawOptions* opt, int highest,
                              int minX, int minY, int maxX, int maxY) {
    const bool raised = cam->projection != OPX_PROJ_FLAT;
    const int frames = opx_sheet_frame_count(&tileset->sheet);
    for (int y = minY; y <= maxY; y++) {
        for (int x = minX; x <= maxX; x++) {
            const OPXTile* tile = &map->tiles[y * map->width + x];
            if ((int)tile->id == opt->skipId) continue;
            int frame = tile->id;
            if (frame >= frames) continue;

            int h = raised ? tile->height : 0;
            const bool iso = cam->projection == OPX_PROJ_ISO;
            const int layer = h > 0 && opt->raisedLayer >= 0 ? opt->raisedLayer : opt->layer;
            uint8_t alpha = 255;
            if (h > 0 && iso && opt->seenCount > 0 && in_the_way(map, cam, opt, x, y, h)) {
                // Only its footprint and a hint of its top are left
                alpha = 70;
                if (!opt->topsOnly) draw_one(r, map, tileset, cam, x, y, 0, frame, opt->sideShade, opt->layer, 0, 255);
            } else if (h > 0 && !opt->topsOnly && iso) {
                draw_iso_sides(r, map, tileset, cam, opt, x, y, h, frame, layer);
            } else if (h > 0 && !opt->topsOnly) {
                // Cliff faces: from the neighbour in front up to the top tile
                for (int lvl = height_at(map, x, y + 1); lvl < h; lvl++)
                    draw_one(r, map, tileset, cam, x, y, (float)lvl, frame, opt->sideShade, layer, 0, 255);
            }
            draw_one(r, map, tileset, cam, x, y, (float)h, frame, top_shade(opt, highest, h), layer, 0, alpha);
        }
    }
}

// ── Tiles kept on the GPU ─────────────────────────────────────────────────────
// For flat and top-down 2.5D maps under the characters. Each chunk is made once into a list of
// tile images in the same order as above, and made again only when a tile in it (or in the row
// below, which its cliff faces depend on) or a setting changes.

typedef struct {
    OPXTileInstance* tiles;
    uint32_t         count, capacity;
    OPXTileRun*      runs;
    int              runCount, runCapacity;
} ChunkBuild;

static uint64_t mix64(uint64_t h, uint64_t v) {
    for (int i = 0; i < 8; i++) {
        h ^= (v >> (i * 8)) & 0xFF;
        h *= 1099511628211u;
    }
    return h;
}

static uint64_t mix_float(uint64_t h, float f) {
    uint32_t bits;
    memcpy(&bits, &f, sizeof(bits));
    return mix64(h, bits);
}

// Everything that changes how every tile looks
static uint64_t settings_hash(const OPXSpriteRenderer* r, const OPXTileset* ts, const OPXTileDrawOptions* opt,
                              bool raised, int highest) {
    uint64_t h = 14695981039346656037u;
    h = mix64(h, ts->texture.id);
    h = mix64(h, (uint64_t)opx_sheet_frame_count(&ts->sheet));
    h = mix64(h, (uint64_t)ts->sheet.columns);
    for (int i = 0; i < ts->effectCount; i++) {
        const OPXTileEffect* e = &ts->effects[i];
        h = mix64(h, ((uint64_t)e->id << 32) | (uint32_t)e->frames);
        h = mix_float(h, e->fps);
        h = mix64(h, e->shader.id);
    }
    h = mix64(h, (uint64_t)(uint32_t)opt->skipId);
    h = mix64(h, ((uint64_t)opt->sideShade << 16) | ((uint64_t)opt->heightShade << 8) | (opt->topsOnly ? 1u : 0u));
    h = mix64(h, raised ? 1u : 0u);
    h = mix64(h, opt->heightShade ? (uint64_t)highest : 0u);
    h = mix64(h, r->srgbTarget ? 1u : 0u);
    return h;
}

static bool add_instance(ChunkBuild* b, int x, int y, int level, int frame, const OPXTileEffect* e,
                         float shade) {
    if (b->count == b->capacity) {
        uint32_t bigger = b->capacity ? b->capacity * 2 : 2048;
        OPXTileInstance* grown = realloc(b->tiles, sizeof(OPXTileInstance) * bigger);
        if (!grown) return false;
        b->tiles = grown;
        b->capacity = bigger;
    }
    uint32_t shader = e ? e->shader.id : 0;
    if (b->runCount == 0 || b->runs[b->runCount - 1].shader != shader) {
        if (b->runCount == b->runCapacity) {
            int bigger = b->runCapacity ? b->runCapacity * 2 : 16;
            OPXTileRun* grown = realloc(b->runs, sizeof(OPXTileRun) * (size_t)bigger);
            if (!grown) return false;
            b->runs = grown;
            b->runCapacity = bigger;
        }
        b->runs[b->runCount++] = (OPXTileRun){b->count, 0, shader};
    }
    b->runs[b->runCount - 1].count++;
    b->tiles[b->count++] = (OPXTileInstance){
        (float)x, (float)y, (float)level, (float)frame,
        e && e->frames > 1 ? (float)e->frames : 0.0f, e ? e->fps : 0.0f, shade, 0.0f};
    return true;
}

static float shade_light(const OPXSpriteRenderer* r, uint8_t shade) {
    return r->srgbTarget ? r->srgbTable[shade] : (float)shade / 255.0f;
}

static bool build_chunk(const OPXSpriteRenderer* r, const OPXTilemap* map, const OPXTileset* ts,
                        const OPXTileDrawOptions* opt, bool raised, int highest, int x0, int y0, int x1, int y1,
                        ChunkBuild* b) {
    b->count = 0;
    b->runCount = 0;
    const int frames = opx_sheet_frame_count(&ts->sheet);
    const float side = shade_light(r, opt->sideShade);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const OPXTile* tile = &map->tiles[y * map->width + x];
            if ((int)tile->id == opt->skipId || tile->id >= frames) continue;
            const OPXTileEffect* e = effect_of(ts, tile->id);
            int h = raised ? tile->height : 0;
            if (h > 0 && !opt->topsOnly) {
                for (int lvl = height_at(map, x, y + 1); lvl < h; lvl++)
                    if (!add_instance(b, x, y, lvl, tile->id, e, side)) return false;
            }
            if (!add_instance(b, x, y, h, tile->id, e, shade_light(r, top_shade(opt, highest, h)))) return false;
        }
    }
    return true;
}

// The tiles of one chunk, and the row below it: what its pictures are made from
static uint64_t chunk_hash(uint64_t h, const OPXTilemap* map, int x0, int y0, int x1, int y1, bool raised, int* highest) {
    int lastRow = raised && y1 + 1 < map->height ? y1 + 1 : y1;
    int top = 0;
    for (int y = y0; y <= lastRow; y++) {
        const OPXTile* row = &map->tiles[y * map->width];
        for (int x = x0; x <= x1; x++) {
            uint32_t v = (uint32_t)row[x].id | ((uint32_t)row[x].height << 16);
            h = (h ^ v) * 1099511628211u;
            if (row[x].height > top) top = row[x].height;
        }
    }
    *highest = top;
    return h;
}

static void draw_kept(OPXSpriteRenderer* r, const OPXTilemap* map, const OPXTileset* ts, const OPXCamera* cam,
                      const OPXTileDrawOptions* opt, int highest, int minX, int minY, int maxX, int maxY) {
    const bool raised = cam->projection != OPX_PROJ_FLAT;
    const uint64_t settings = settings_hash(r, ts, opt, raised, highest);
    OPXTileLook look = {
        .texture = ts->texture, .columns = ts->sheet.columns, .cellW = ts->sheet.cellW, .cellH = ts->sheet.cellH,
        .spacing = ts->sheet.spacing, .margin = ts->sheet.margin, .frameCount = opx_sheet_frame_count(&ts->sheet),
        .tileSize = map->tileSize, .heightScale = raised ? cam->heightScale : 0.0f,
        .camera = vec2(cam->position.x, cam->position.y),
        .middle = vec2(cam->viewW * 0.5f + cam->shake.x, cam->viewH * 0.5f + cam->shake.y),
        .zoom = cam->zoom,
    };
    static ChunkBuild build;   // kept, so making chunks allocates only when one is bigger than before
    const int C = OPX_TILE_CHUNK;
    for (int cy = minY / C; cy <= maxY / C; cy++) {
        for (int cx = minX / C; cx <= maxX / C; cx++) {
            int x0 = cx * C, y0 = cy * C;
            int x1 = x0 + C - 1 < map->width - 1 ? x0 + C - 1 : map->width - 1;
            int y1 = y0 + C - 1 < map->height - 1 ? y0 + C - 1 : map->height - 1;
            int chunkHighest = 0;
            uint64_t hash = chunk_hash(settings, map, x0, y0, x1, y1, raised, &chunkHighest);
            if (raised && chunkHighest > highest) note_height(map, chunkHighest);
            int kept = opx_tile_chunk_find(r, map, cx, cy, hash);
            if (kept < 0 && build_chunk(r, map, ts, opt, raised, highest, x0, y0, x1, y1, &build))
                kept = opx_tile_chunk_keep(r, map, cx, cy, hash, build.tiles, build.count, build.runs, build.runCount);
            if (kept < 0) {   // no memory or room to keep it: drawn as sprites this frame
                int sx0 = x0 > minX ? x0 : minX, sy0 = y0 > minY ? y0 : minY;
                int sx1 = x1 < maxX ? x1 : maxX, sy1 = y1 < maxY ? y1 : maxY;
                draw_tile_sprites(r, map, ts, cam, opt, highest, sx0, sy0, sx1, sy1);
                continue;
            }
            opx_tile_chunk_draw(r, kept, &look, opt->layer);
        }
    }
}

void opx_tilemap_draw(OPXSpriteRenderer* r, const OPXTilemap* map, const OPXTileset* tileset,
                      const OPXCamera* cam, const OPXTileDrawOptions* options) {
    OPXTileDrawOptions opt = options ? *options : opx_tile_draw_options();
    if (!map || !map->tiles || !tileset || tileset->sheet.cellW <= 0) return;

    int minX, minY, maxX, maxY;
    opx_tilemap_visible_range(map, cam, &minX, &minY, &maxX, &maxY);
    if (minX > maxX || minY > maxY) return;
    const bool raised = cam->projection != OPX_PROJ_FLAT;
    int highest = raised ? highest_tile(map, true) : 0;

    // Kept on the GPU unless the tiles must sort with characters one by one,
    // or the tiles are a trimmed texture, which the tile shader cannot read (levels never use one)
    const uint32_t id = tileset->texture.id;
    bool trimmed = id < OPX_MAX_TEXTURES && r && r->textures[id].trimmed;
    bool kept = opx_tiles_on_gpu(r) && !trimmed && (!raised || opt.raisedLayer < 0) && cam->projection != OPX_PROJ_ISO && opt.layer < OPX_LAYER_OBJECTS;
    if (kept) draw_kept(r, map, tileset, cam, &opt, highest, minX, minY, maxX, maxY);
    else draw_tile_sprites(r, map, tileset, cam, &opt, highest, minX, minY, maxX, maxY);
}
