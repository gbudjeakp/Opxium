#ifndef OPXIUM_MAPGEN_H
#define OPXIUM_MAPGEN_H

#include "terrain.h"

// More ways to fill a tilemap from a seed: caves, rooms joined by corridors, rivers and biomes.
// The same parameters always give the same map, on every platform. For noise islands and hills
// see terrain.h; rivers and biomes are made to be applied on top of that.

// What the cave and room generators write into the map
typedef struct {
    uint16_t floorId, wallId;
    uint8_t  wallHeight;   // height of wall tiles; floors are 0. Walls are also OPX_TILE_BLOCKED
} OPXMapTiles;

// ── Caves ─────────────────────────────────────────────────────────────────────

typedef struct {
    uint32_t    seed;
    float       fill;       // 0..1: how much of the map starts as wall (default 0.45; below about
                            // 0.4 gives one big hall, above about 0.5 small pockets)
    int         smoothing;  // how many times the walls are rounded off (default 5)
    OPXMapTiles tiles;
} OPXCaveParams;

OPXCaveParams opx_cave_default_params(void);

// Fills the map with one connected cave, closed at the edges: small pockets that cannot be reached
// are filled in. Returns the number of floor tiles, so 0 means nothing was left (lower `fill`).
int opx_cave_generate(OPXTilemap* map, const OPXCaveParams* params);

// ── Rooms ─────────────────────────────────────────────────────────────────────

typedef struct { int x, y, width, height; } OPXRoom;   // in tiles, walls not included

typedef struct {
    uint32_t    seed;
    int         attempts;          // how many rooms to try to place (default 40)
    int         minSize, maxSize;  // room width and height in tiles (default 4 to 10)
    int         corridorWidth;     // in tiles (default 1)
    OPXMapTiles tiles;
} OPXRoomParams;

OPXRoomParams opx_rooms_default_params(void);

// Fills the map with rooms that do not touch, every one reachable through corridors. Writes up to
// `capacity` of them to `rooms` (may be NULL) in the order they are joined, so the first makes a
// good start and the last a good exit. Returns how many rooms the map has.
int opx_rooms_generate(OPXTilemap* map, const OPXRoomParams* params, OPXRoom* rooms, int capacity);

// ── Rivers ────────────────────────────────────────────────────────────────────

typedef struct {
    uint32_t seed;
    int      count;        // how many rivers to try (default 3)
    int      minSource;    // lowest height a river may start at (default 3)
    int      fordEvery;    // leave a shallow, walkable tile after this many river tiles so rivers do
                           // not cut the map in two (default 6; 0 for none)
    uint16_t waterId;      // default OPX_TERRAIN_WATER
    uint16_t fordId;       // default OPX_TERRAIN_SAND
} OPXRiverParams;

OPXRiverParams opx_rivers_default_params(void);

// Carves rivers from high ground to the nearest water (or the edge of the map), never flowing
// uphill: where the ground rises on the way, the river cuts through it. River tiles get `waterId`
// and OPX_TILE_BLOCKED. Returns how many rivers were made.
int opx_rivers_carve(OPXTilemap* map, const OPXRiverParams* params);

// ── Biomes ────────────────────────────────────────────────────────────────────

// "Ground this high and this wet becomes this tile." Ranges include both ends.
typedef struct {
    uint8_t  minHeight, maxHeight;
    float    minMoisture, maxMoisture;   // 0 (dry) to 1 (wet)
    uint16_t id;
} OPXBiomeRule;

typedef struct {
    uint32_t            seed;
    float               scale;      // size of wet and dry regions in tiles (default 20)
    const OPXBiomeRule* rules;      // NULL for the built-in forest, swamp and desert rules
    int                 ruleCount;
} OPXBiomeParams;

OPXBiomeParams opx_biomes_default_params(void);

// Gives every walkable tile the id of the first rule that matches its height and the moisture
// there. Tiles that match no rule, and blocked tiles, keep their id.
void opx_biomes_apply(OPXTilemap* map, const OPXBiomeParams* params);

// The moisture opx_biomes_apply sees at a tile, for example to scatter more trees where it is wet
float opx_biome_moisture(const OPXBiomeParams* params, int x, int y);

#endif // OPXIUM_MAPGEN_H
