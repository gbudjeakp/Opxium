#include "opxium/tilemap.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// ── Building and changing maps ────────────────────────────────────────────────

bool opx_tilemap_set(OPXTilemap* map, int x, int y, OPXTile tile) {
    OPXTile* t = opx_tilemap_at(map, x, y);
    if (!t) return false;
    *t = tile;
    return true;
}

void opx_tilemap_fill(OPXTilemap* map, OPXTile tile) {
    for (int i = 0; i < map->width * map->height; i++) map->tiles[i] = tile;
}

void opx_tilemap_fill_rect(OPXTilemap* map, int x, int y, int w, int h, OPXTile tile) {
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w > map->width ? map->width : x + w, y1 = y + h > map->height ? map->height : y + h;
    for (int ty = y0; ty < y1; ty++)
        for (int tx = x0; tx < x1; tx++) map->tiles[ty * map->width + tx] = tile;
}

void opx_tilemap_outline_rect(OPXTilemap* map, int x, int y, int w, int h, OPXTile tile) {
    if (w <= 0 || h <= 0) return;
    for (int tx = x; tx < x + w; tx++) {
        opx_tilemap_set(map, tx, y, tile);
        opx_tilemap_set(map, tx, y + h - 1, tile);
    }
    for (int ty = y; ty < y + h; ty++) {
        opx_tilemap_set(map, x, ty, tile);
        opx_tilemap_set(map, x + w - 1, ty, tile);
    }
}

void opx_tilemap_line(OPXTilemap* map, int x0, int y0, int x1, int y1, OPXTile tile) {
    // Bresenham: one tile per step along the longer direction
    int dx = abs(x1 - x0), dy = -abs(y1 - y0);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        opx_tilemap_set(map, x0, y0, tile);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void opx_tilemap_fill_circle(OPXTilemap* map, int cx, int cy, float radius, OPXTile tile) {
    int r = (int)ceilf(radius);
    float most = radius * radius + 0.25f;   // a little extra so small circles are round, not a plus
    for (int y = -r; y <= r; y++)
        for (int x = -r; x <= r; x++)
            if ((float)(x * x + y * y) <= most) opx_tilemap_set(map, cx + x, cy + y, tile);
}

int opx_tilemap_flood_fill(OPXTilemap* map, int x, int y, OPXTile tile) {
    const OPXTile* start = opx_tilemap_at(map, x, y);
    if (!start) return 0;
    uint16_t from = start->id;   // `seen` stops it going round for ever when tile.id is the same
    int count = map->width * map->height;
    int* stack = malloc(sizeof(int) * (size_t)count);
    unsigned char* seen = calloc((size_t)count, 1);
    if (!stack || !seen) { free(stack); free(seen); return 0; }

    int top = 0, changed = 0;
    stack[top++] = y * map->width + x;
    seen[y * map->width + x] = 1;
    while (top > 0) {
        int i = stack[--top];
        map->tiles[i] = tile;
        changed++;
        int tx = i % map->width, ty = i / map->width;
        const int nx[4] = {tx + 1, tx - 1, tx, tx}, ny[4] = {ty, ty, ty + 1, ty - 1};
        for (int k = 0; k < 4; k++) {
            if (!opx_tilemap_in_bounds(map, nx[k], ny[k])) continue;
            int j = ny[k] * map->width + nx[k];
            if (seen[j] || map->tiles[j].id != from) continue;
            seen[j] = 1;
            stack[top++] = j;
        }
    }
    free(stack);
    free(seen);
    return changed;
}

void opx_tilemap_set_flags_for(OPXTilemap* map, uint16_t id, uint8_t flags) {
    for (int i = 0; i < map->width * map->height; i++)
        if (map->tiles[i].id == id) map->tiles[i].flags = flags;
}

void opx_tilemap_paste(OPXTilemap* map, int x, int y, const OPXTilemap* stamp) {
    for (int sy = 0; sy < stamp->height; sy++)
        for (int sx = 0; sx < stamp->width; sx++) {
            OPXTile t = stamp->tiles[sy * stamp->width + sx];
            if (t.id != OPX_TILE_NONE) opx_tilemap_set(map, x + sx, y + sy, t);
        }
}

bool opx_tilemap_copy_rect(OPXTilemap* out, const OPXTilemap* map, int x, int y, int w, int h) {
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > map->width || y + h > map->height) return false;
    if (!opx_tilemap_create(out, w, h, map->tileSize)) return false;
    for (int ty = 0; ty < h; ty++)
        memcpy(&out->tiles[ty * w], &map->tiles[(y + ty) * map->width + x], sizeof(OPXTile) * (size_t)w);
    return true;
}

int opx_tilemap_count(const OPXTilemap* map, uint16_t id) {
    int n = 0;
    for (int i = 0; i < map->width * map->height; i++) n += map->tiles[i].id == id;
    return n;
}

bool opx_tilemap_find(const OPXTilemap* map, uint16_t id, OPXTileCoord* out) {
    return opx_tilemap_find_all(map, id, out, 1) > 0;
}

int opx_tilemap_find_all(const OPXTilemap* map, uint16_t id, OPXTileCoord* out, int max) {
    int n = 0;
    for (int i = 0; i < map->width * map->height; i++) {
        if (map->tiles[i].id != id) continue;
        if (out && n < max) out[n] = (OPXTileCoord){i % map->width, i / map->width};
        n++;
    }
    return n;
}

// ── Where tiles are in the world ──────────────────────────────────────────────

OPXRect opx_tilemap_tile_rect(const OPXTilemap* map, OPXTileCoord tile) {
    return opx_rect((float)tile.x * map->tileSize, (float)tile.y * map->tileSize, map->tileSize, map->tileSize);
}

OPXRect opx_tilemap_bounds(const OPXTilemap* map) {
    return opx_rect(0, 0, (float)map->width * map->tileSize, (float)map->height * map->tileSize);
}

OPXTile* opx_tilemap_at_world(const OPXTilemap* map, Vec2 position) {
    OPXTileCoord c = opx_tilemap_world_to_tile(map, position);
    return opx_tilemap_at(map, c.x, c.y);
}

Vec2 opx_tilemap_snap(const OPXTilemap* map, Vec2 position) {
    return opx_tilemap_tile_center(map, opx_tilemap_world_to_tile(map, position));
}

// ── Autotiling ────────────────────────────────────────────────────────────────

static bool is_terrain(const OPXAutotile* rule, uint16_t id) {
    if (id == rule->terrain) return true;
    for (int i = 0; i < 16; i++) if (rule->tiles[i] == id) return true;
    return false;
}

static bool terrain_at(const OPXTilemap* map, const OPXAutotile* rule, int x, int y) {
    const OPXTile* t = opx_tilemap_at(map, x, y);
    return t ? is_terrain(rule, t->id) : rule->edgesMatch;
}

int opx_autotile_mask(const OPXTilemap* map, const OPXAutotile* rule, int x, int y) {
    return (terrain_at(map, rule, x, y - 1) ? OPX_AUTO_UP : 0) | (terrain_at(map, rule, x + 1, y) ? OPX_AUTO_RIGHT : 0) |
           (terrain_at(map, rule, x, y + 1) ? OPX_AUTO_DOWN : 0) | (terrain_at(map, rule, x - 1, y) ? OPX_AUTO_LEFT : 0);
}

int opx_tilemap_autotile(OPXTilemap* map, const OPXAutotile* rule) {
    int count = map->width * map->height;
    signed char* masks = malloc((size_t)count);
    if (!masks) return 0;
    // Every mask first, so a tile changed early does not change what its neighbour sees
    for (int i = 0; i < count; i++)
        masks[i] = is_terrain(rule, map->tiles[i].id) ? (signed char)opx_autotile_mask(map, rule, i % map->width, i / map->width) : -1;
    int changed = 0;
    for (int i = 0; i < count; i++) {
        if (masks[i] < 0) continue;
        uint16_t id = rule->tiles[(int)masks[i]];
        if (map->tiles[i].id != id) { map->tiles[i].id = id; changed++; }
    }
    free(masks);
    return changed;
}

OPXAutotile opx_autotile_3x3(uint16_t terrain, int firstTile, int columns) {
    OPXAutotile rule = {.terrain = terrain};
    for (int mask = 0; mask < 16; mask++) {
        bool up = mask & OPX_AUTO_UP, down = mask & OPX_AUTO_DOWN;
        bool left = mask & OPX_AUTO_LEFT, right = mask & OPX_AUTO_RIGHT;
        int row = !up ? 0 : !down ? 2 : 1;          // nothing above: the top row, with its edge
        int col = left && right ? 1 : right ? 0 : left ? 2 : 1;
        rule.tiles[mask] = (uint16_t)(firstTile + row * columns + col);
    }
    return rule;
}
