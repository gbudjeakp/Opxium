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

typedef struct OPXTilemap {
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

// ── Building and changing maps ────────────────────────────────────────────────
// Everything here is safe at the edges: the parts outside the map are skipped.
//
//   opx_tilemap_fill(&map, opx_tile(OPX_TILE_NONE, 0));                     // empty sky
//   opx_tilemap_fill_rect(&map, 0, 12, map.width, 3, opx_tile(GROUND, OPX_TILE_BLOCKED));
//   opx_tilemap_outline_rect(&map, 4, 4, 8, 6, opx_tile(WALL, OPX_TILE_BLOCKED));   // a room
//   opx_tilemap_autotile(&map, &(OPXAutotile){...});                         // edges and corners

// A tile with no height, to give to the functions below
static inline OPXTile opx_tile(uint16_t id, uint8_t flags) { return (OPXTile){id, 0, flags}; }

bool opx_tilemap_set(OPXTilemap* map, int x, int y, OPXTile tile);   // false outside the map
void opx_tilemap_fill(OPXTilemap* map, OPXTile tile);
void opx_tilemap_fill_rect(OPXTilemap* map, int x, int y, int w, int h, OPXTile tile);
// Only the edge of the rectangle, one tile thick: the walls of a room
void opx_tilemap_outline_rect(OPXTilemap* map, int x, int y, int w, int h, OPXTile tile);
// Every tile the straight line from one tile to the other passes
void opx_tilemap_line(OPXTilemap* map, int x0, int y0, int x1, int y1, OPXTile tile);
void opx_tilemap_fill_circle(OPXTilemap* map, int cx, int cy, float radius, OPXTile tile);
// Like a paint bucket: the tiles joined to (x, y) that have its id, and theirs, become `tile`.
// Returns how many changed.
int  opx_tilemap_flood_fill(OPXTilemap* map, int x, int y, OPXTile tile);

// Puts every flag in `flags` on each tile with this id, and takes them off every other tile with
// this id that has them: "tile 5 is a wall" after a map is made or loaded.
void opx_tilemap_set_flags_for(OPXTilemap* map, uint16_t id, uint8_t flags);

// Copies a small map (a room, a tree, a house) into a bigger one with its top left at (x, y).
// Tiles with id OPX_TILE_NONE in `stamp` are holes: what is under them stays.
void opx_tilemap_paste(OPXTilemap* map, int x, int y, const OPXTilemap* stamp);
// A new map with a copy of a part of this one; destroy it when done. False outside or out of memory.
bool opx_tilemap_copy_rect(OPXTilemap* out, const OPXTilemap* map, int x, int y, int w, int h);

int  opx_tilemap_count(const OPXTilemap* map, uint16_t id);
// The first tile with this id, row by row from the top left. False if there is none.
bool opx_tilemap_find(const OPXTilemap* map, uint16_t id, OPXTileCoord* out);
// Every tile with this id, up to `max` of them. Returns how many there are, which may be more.
int  opx_tilemap_find_all(const OPXTilemap* map, uint16_t id, OPXTileCoord* out, int max);

// ── Where tiles are in the world ──────────────────────────────────────────────

OPXRect  opx_tilemap_tile_rect(const OPXTilemap* map, OPXTileCoord tile);   // the square it covers
OPXRect  opx_tilemap_bounds(const OPXTilemap* map);                          // the whole map
OPXTile* opx_tilemap_at_world(const OPXTilemap* map, Vec2 position);         // NULL outside
// The middle of the tile under a point: for snapping things to the grid
Vec2     opx_tilemap_snap(const OPXTilemap* map, Vec2 position);

// ── Autotiling ────────────────────────────────────────────────────────────────
// Draw with one tile, "wall", and let the map pick the piece with the right edges and corners.
//
// Which of the four neighbours are the same terrain makes a number from 0 to 15: up 1, right 2,
// down 4, left 8. tiles[that number] is the tile used there. So tiles[0] stands alone, tiles[15]
// has walls all round (the middle), tiles[4] has one only below it (the top of a pillar), and so on.

#define OPX_AUTO_UP    1
#define OPX_AUTO_RIGHT 2
#define OPX_AUTO_DOWN  4
#define OPX_AUTO_LEFT  8

typedef struct {
    uint16_t terrain;     // the id you draw with. A tile already set from `tiles` counts too, so it
                          // can be run again after the map changes
    uint16_t tiles[16];
    bool     edgesMatch;  // the outside of the map counts as the same terrain (no edge at the border)
} OPXAutotile;

// For the common tileset that has the terrain as a 3x3 block: corners, edges and the middle, with
// its top left at `firstTile` in a tileset `columns` tiles wide. Places that fit none of the nine
// (a lone tile, a strip one tile thick) get the nearest one.
OPXAutotile opx_autotile_3x3(uint16_t terrain, int firstTile, int columns);

// Which neighbours of (x, y) are the terrain, as OPX_AUTO_ bits
int opx_autotile_mask(const OPXTilemap* map, const OPXAutotile* rule, int x, int y);

// Changes every tile of the terrain to the piece that fits. Flags and heights stay. Returns how
// many tiles it changed.
int opx_tilemap_autotile(OPXTilemap* map, const OPXAutotile* rule);

// ── Files ─────────────────────────────────────────────────────────────────────
// JSON: {"width":W,"height":H,"tileSize":S,"ids":[...],"heights":[...],"flags":[...]}
// Each array has width*height numbers in row-major order.

bool opx_tilemap_parse(OPXTilemap* map, const char* json);

// Reads assets/<file> (for example "tilemaps/level1.json")
bool opx_tilemap_load(OPXTilemap* map, const OPXProject* project, const char* file);

// Writes assets/<file>; the destination folder must already exist
bool opx_tilemap_save(const OPXTilemap* map, const OPXProject* project, const char* file);

#endif // OPXIUM_TILEMAP_H
