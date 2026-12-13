#ifndef OPXIUM_TILEMAP_H
#define OPXIUM_TILEMAP_H

#include "math.h"
#include "project.h"

// Tile flags
#define OPX_TILE_BLOCKED   0x01  // impassable (water, walls)
#define OPX_TILE_ONEWAY    0x02  // side-view platforms: solid from above, passable from below and the sides
#define OPX_TILE_HAZARD    0x04  // harmful to touch (spikes, lava); does not block movement, your game decides what it does
#define OPX_TILE_LADDER    0x20  // can be climbed. Side view: see platformer.h. Seen from above: every side of this
                                 // raised tile is a ladder (see body25.h).
// Side view only (see platformer.h); top-down movement and pathfinding ignore these
#define OPX_TILE_SLOPE_UP   0x08  // "/" ground that rises to the right, one tile high
#define OPX_TILE_SLOPE_DOWN 0x10  // "\" ground that falls to the right, one tile high
// With one of the above: a gentle slope, two tiles long and one high. LOW is the half at the foot
// and HIGH the half at the top, so from left to right "/" is LOW, HIGH and "\" is HIGH, LOW.
#define OPX_TILE_SLOPE_LOW  0x40
#define OPX_TILE_SLOPE_HIGH 0x80

// Tile id that draws nothing (use it for empty space in side-view maps)
#define OPX_TILE_NONE      0xFFFF

// Pass as maxStep to ignore height differences
#define OPX_NO_STEP_LIMIT  1e9f

// One grid cell. `id` is game-defined (which sprite/material); `height` is the elevation in
// whole levels (the "2.5D" part); `flags` are OPX_TILE_* bits.
typedef struct {
    uint16_t id;
    uint8_t  height;
    uint8_t  flags;
} OPXTile;

typedef struct {
    int      width;
    int      height;
    float    tileSize;   // world units per tile edge
    OPXTile* tiles;      // row-major, width * height
} OPXTilemap;

typedef struct { int x, y; } OPXTileCoord;

// ── Lifecycle ─────────────────────────────────────────────────────────────────

// Allocates a zeroed map. Returns false for non-positive sizes or out of memory.
bool opx_tilemap_create(OPXTilemap* map, int width, int height, float tileSize);
void opx_tilemap_destroy(OPXTilemap* map);

// ── Access ────────────────────────────────────────────────────────────────────

bool     opx_tilemap_in_bounds(const OPXTilemap* map, int x, int y);
OPXTile* opx_tilemap_at(const OPXTilemap* map, int x, int y); // NULL when out of bounds

OPXTileCoord opx_tilemap_world_to_tile(const OPXTilemap* map, Vec2 position);
Vec2         opx_tilemap_tile_center(const OPXTilemap* map, OPXTileCoord tile);

// The shape of a slope tile: how high its surface is at the left and right edge, from 0 (the bottom
// of the tile) to 1 (the top). In between it is a straight line. False if it is not a slope.
bool opx_tile_slope(uint8_t flags, float* left, float* right);

// ── Collision queries ─────────────────────────────────────────────────────────

// Out-of-bounds tiles count as blocked
bool opx_tilemap_is_blocked(const OPXTilemap* map, int x, int y);

// True if an agent can walk from one tile to the next: both in bounds, target not blocked,
// and the height difference (up or down) is at most maxStep.
bool opx_tilemap_can_step(const OPXTilemap* map, OPXTileCoord from, OPXTileCoord to, float maxStep);

// True if any tile under the box (centre `position`, half size `halfExtents`) has `flag` set.
// Tiles outside the map are ignored.
bool opx_tilemap_touches_flag(const OPXTilemap* map, Vec2 position, Vec2 halfExtents, uint8_t flag);

// Moves an axis-aligned box (centre `position`, half size `halfExtents`) by `delta`, sliding
// along blocked tiles. A tile blocks if it is OPX_TILE_BLOCKED, out of bounds, or higher than
// groundHeight + maxStep. Returns the new centre. X and Y are resolved separately so the box
// slides along walls.
Vec2 opx_tilemap_move_box(const OPXTilemap* map, Vec2 position, Vec2 halfExtents, Vec2 delta,
                          float groundHeight, float maxStep);

// ── Files ─────────────────────────────────────────────────────────────────────
// JSON: {"width":W,"height":H,"tileSize":S,"ids":[...],"heights":[...],"flags":[...]}
// Each array has width*height numbers in row-major order.

bool opx_tilemap_parse(OPXTilemap* map, const char* json);

// Reads assets/<file> (for example "tilemaps/level1.json")
bool opx_tilemap_load(OPXTilemap* map, const OPXProject* project, const char* file);

// Writes assets/<file>; the destination folder must already exist
bool opx_tilemap_save(const OPXTilemap* map, const OPXProject* project, const char* file);

#endif // OPXIUM_TILEMAP_H
