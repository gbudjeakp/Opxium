#include "opxium/tilemap.h"
#include "cJSON.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_MAP_DIMENSION 16384

bool opx_tilemap_create(OPXTilemap* map, int width, int height, float tileSize) {
    memset(map, 0, sizeof(*map));
    if (width <= 0 || height <= 0 || width > MAX_MAP_DIMENSION || height > MAX_MAP_DIMENSION ||
        !(tileSize > 0.0f))
        return false;

    map->tiles = calloc((size_t)width * (size_t)height, sizeof(OPXTile));
    if (!map->tiles) return false;
    map->width    = width;
    map->height   = height;
    map->tileSize = tileSize;
    return true;
}

void opx_tilemap_destroy(OPXTilemap* map) {
    free(map->tiles);
    memset(map, 0, sizeof(*map));
}

bool opx_tilemap_in_bounds(const OPXTilemap* map, int x, int y) {
    return x >= 0 && y >= 0 && x < map->width && y < map->height;
}

OPXTile* opx_tilemap_at(const OPXTilemap* map, int x, int y) {
    return opx_tilemap_in_bounds(map, x, y) ? &map->tiles[(size_t)y * (size_t)map->width + (size_t)x] : NULL;
}

OPXTileCoord opx_tilemap_world_to_tile(const OPXTilemap* map, Vec2 position) {
    return (OPXTileCoord){(int)floorf(position.x / map->tileSize), (int)floorf(position.y / map->tileSize)};
}

Vec2 opx_tilemap_tile_center(const OPXTilemap* map, OPXTileCoord tile) {
    return vec2(((float)tile.x + 0.5f) * map->tileSize, ((float)tile.y + 0.5f) * map->tileSize);
}

// ── Collision ─────────────────────────────────────────────────────────────────

bool opx_tile_slope(uint8_t flags, float* left, float* right) {
    bool up = flags & OPX_TILE_SLOPE_UP;
    if (!up && !(flags & OPX_TILE_SLOPE_DOWN)) return false;
    bool lowHalf = flags & OPX_TILE_SLOPE_LOW, highHalf = flags & OPX_TILE_SLOPE_HIGH;
    float foot = highHalf && !lowHalf ? 0.5f : 0.0f;
    float top  = lowHalf && !highHalf ? 0.5f : 1.0f;
    *left  = up ? foot : top;
    *right = up ? top : foot;
    return true;
}

bool opx_tilemap_is_blocked(const OPXTilemap* map, int x, int y) {
    const OPXTile* t = opx_tilemap_at(map, x, y);
    return !t || (t->flags & OPX_TILE_BLOCKED);
}

bool opx_tilemap_can_step(const OPXTilemap* map, OPXTileCoord from, OPXTileCoord to, float maxStep) {
    const OPXTile* a = opx_tilemap_at(map, from.x, from.y);
    const OPXTile* b = opx_tilemap_at(map, to.x, to.y);
    if (!a || !b || (b->flags & OPX_TILE_BLOCKED)) return false;
    return fabsf((float)b->height - (float)a->height) <= maxStep;
}

bool opx_tilemap_touches_flag(const OPXTilemap* map, Vec2 position, Vec2 halfExtents, uint8_t flag) {
    const float eps = 0.001f;
    int x0 = (int)floorf((position.x - halfExtents.x) / map->tileSize);
    int x1 = (int)floorf((position.x + halfExtents.x - eps) / map->tileSize);
    int y0 = (int)floorf((position.y - halfExtents.y) / map->tileSize);
    int y1 = (int)floorf((position.y + halfExtents.y - eps) / map->tileSize);

    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const OPXTile* t = opx_tilemap_at(map, x, y);
            if (t && (t->flags & flag)) return true;
        }
    }
    return false;
}

static bool tile_stops_box(const OPXTilemap* map, int x, int y, float groundHeight, float maxStep) {
    const OPXTile* t = opx_tilemap_at(map, x, y);
    if (!t || (t->flags & OPX_TILE_BLOCKED)) return true;
    return (float)t->height > groundHeight + maxStep;
}

static bool box_blocked(const OPXTilemap* map, Vec2 pos, Vec2 half, float groundHeight, float maxStep) {
    const float eps = map->tileSize * 1e-4f;
    int x0 = (int)floorf((pos.x - half.x) / map->tileSize);
    int x1 = (int)floorf((pos.x + half.x - eps) / map->tileSize);
    int y0 = (int)floorf((pos.y - half.y) / map->tileSize);
    int y1 = (int)floorf((pos.y + half.y - eps) / map->tileSize);

    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (tile_stops_box(map, x, y, groundHeight, maxStep)) return true;
    return false;
}

Vec2 opx_tilemap_move_box(const OPXTilemap* map, Vec2 position, Vec2 halfExtents, Vec2 delta,
                          float groundHeight, float maxStep) {
    const float ts  = map->tileSize;
    const float eps = ts * 1e-3f;

    // Sub-step so a fast box cannot tunnel through a thin wall
    float longest = fmaxf(fabsf(delta.x), fabsf(delta.y));
    int steps = (int)ceilf(longest / (ts * 0.5f));
    if (steps < 1) steps = 1;
    Vec2 stepDelta = vec2_scale(delta, 1.0f / (float)steps);

    Vec2 pos = position;
    for (int i = 0; i < steps; i++) {
        if (stepDelta.x != 0.0f) {
            Vec2 next = vec2(pos.x + stepDelta.x, pos.y);
            if (box_blocked(map, next, halfExtents, groundHeight, maxStep)) {
                if (stepDelta.x > 0.0f)
                    next.x = floorf((next.x + halfExtents.x) / ts) * ts - halfExtents.x - eps;
                else
                    next.x = (floorf((next.x - halfExtents.x) / ts) + 1.0f) * ts + halfExtents.x + eps;
                // Never move backwards because of the snap
                if ((stepDelta.x > 0.0f && next.x < pos.x) || (stepDelta.x < 0.0f && next.x > pos.x))
                    next.x = pos.x;
            }
            pos.x = next.x;
        }
        if (stepDelta.y != 0.0f) {
            Vec2 next = vec2(pos.x, pos.y + stepDelta.y);
            if (box_blocked(map, next, halfExtents, groundHeight, maxStep)) {
                if (stepDelta.y > 0.0f)
                    next.y = floorf((next.y + halfExtents.y) / ts) * ts - halfExtents.y - eps;
                else
                    next.y = (floorf((next.y - halfExtents.y) / ts) + 1.0f) * ts + halfExtents.y + eps;
                if ((stepDelta.y > 0.0f && next.y < pos.y) || (stepDelta.y < 0.0f && next.y > pos.y))
                    next.y = pos.y;
            }
            pos.y = next.y;
        }
    }
    return pos;
}

// ── Files ─────────────────────────────────────────────────────────────────────

static bool read_array(const cJSON* json, const char* key, size_t count, double* out) {
    const cJSON* arr = cJSON_GetObjectItemCaseSensitive(json, key);
    if (!cJSON_IsArray(arr) || (size_t)cJSON_GetArraySize(arr) != count) return false;
    size_t i = 0;
    const cJSON* item;
    cJSON_ArrayForEach(item, arr) {
        if (!cJSON_IsNumber(item)) return false;
        out[i++] = item->valuedouble;
    }
    return true;
}

bool opx_tilemap_parse(OPXTilemap* map, const char* text) {
    memset(map, 0, sizeof(*map));
    cJSON* json = cJSON_Parse(text);
    if (!json) {
        fprintf(stderr, "[Opxium Tilemap] Not valid JSON\n");
        return false;
    }

    const cJSON* w = cJSON_GetObjectItemCaseSensitive(json, "width");
    const cJSON* h = cJSON_GetObjectItemCaseSensitive(json, "height");
    const cJSON* s = cJSON_GetObjectItemCaseSensitive(json, "tileSize");
    bool ok = cJSON_IsNumber(w) && cJSON_IsNumber(h) &&
              opx_tilemap_create(map, (int)w->valuedouble, (int)h->valuedouble,
                                 cJSON_IsNumber(s) ? (float)s->valuedouble : 1.0f);
    if (!ok) {
        fprintf(stderr, "[Opxium Tilemap] Needs positive numeric width and height\n");
        cJSON_Delete(json);
        return false;
    }

    size_t count = (size_t)map->width * (size_t)map->height;
    double* values = malloc(count * sizeof(double));
    if (!values) { opx_tilemap_destroy(map); cJSON_Delete(json); return false; }

    ok = read_array(json, "ids", count, values);
    for (size_t i = 0; ok && i < count; i++) map->tiles[i].id = (uint16_t)values[i];
    ok = ok && read_array(json, "heights", count, values);
    for (size_t i = 0; ok && i < count; i++) map->tiles[i].height = (uint8_t)values[i];
    ok = ok && read_array(json, "flags", count, values);
    for (size_t i = 0; ok && i < count; i++) map->tiles[i].flags = (uint8_t)values[i];

    free(values);
    cJSON_Delete(json);
    if (!ok) {
        fprintf(stderr, "[Opxium Tilemap] ids/heights/flags must each hold width*height numbers\n");
        opx_tilemap_destroy(map);
    }
    return ok;
}

bool opx_tilemap_load(OPXTilemap* map, const OPXProject* project, const char* file) {
    char* text = opx_project_read_file(project, OPX_DIR_ASSETS, file, NULL);
    if (!text) {
        memset(map, 0, sizeof(*map));
        fprintf(stderr, "[Opxium Tilemap] assets/%s not found\n", file);
        return false;
    }
    bool ok = opx_tilemap_parse(map, text);
    free(text);
    return ok;
}

bool opx_tilemap_save(const OPXTilemap* map, const OPXProject* project, const char* file) {
    char path[OPX_PATH_MAX];
    if (!map->tiles || !opx_project_resolve(project, OPX_DIR_ASSETS, file, path, sizeof(path)))
        return false;

    size_t count = (size_t)map->width * (size_t)map->height;
    double* ids = malloc(count * sizeof(double));
    double* heights = malloc(count * sizeof(double));
    double* flags = malloc(count * sizeof(double));
    cJSON* json = cJSON_CreateObject();
    char* text = NULL;

    if (ids && heights && flags && json) {
        for (size_t i = 0; i < count; i++) {
            ids[i] = map->tiles[i].id;
            heights[i] = map->tiles[i].height;
            flags[i] = map->tiles[i].flags;
        }
        cJSON_AddNumberToObject(json, "width", map->width);
        cJSON_AddNumberToObject(json, "height", map->height);
        cJSON_AddNumberToObject(json, "tileSize", map->tileSize);
        cJSON_AddItemToObject(json, "ids", cJSON_CreateDoubleArray(ids, (int)count));
        cJSON_AddItemToObject(json, "heights", cJSON_CreateDoubleArray(heights, (int)count));
        cJSON_AddItemToObject(json, "flags", cJSON_CreateDoubleArray(flags, (int)count));
        text = cJSON_PrintUnformatted(json);
    }

    bool ok = false;
    if (text) {
        FILE* f = fopen(path, "wb");
        if (f) {
            ok = fputs(text, f) >= 0;
            ok = (fclose(f) == 0) && ok;
        }
    }
    cJSON_free(text);
    cJSON_Delete(json);
    free(ids); free(heights); free(flags);
    if (!ok) fprintf(stderr, "[Opxium Tilemap] Could not write assets/%s\n", file);
    return ok;
}
