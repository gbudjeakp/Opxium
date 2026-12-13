#ifndef OPXIUM_TERRAIN_H
#define OPXIUM_TERRAIN_H

#include "tilemap.h"

// Tile ids written by the generator (games may map these to any art)
enum {
    OPX_TERRAIN_WATER = 0,
    OPX_TERRAIN_SAND  = 1,
    OPX_TERRAIN_GRASS = 2,
    OPX_TERRAIN_ROCK  = 3,
    OPX_TERRAIN_SNOW  = 4,
    // Written only by opx_biomes_apply with the default rules (see mapgen.h)
    OPX_TERRAIN_FOREST = 5,
    OPX_TERRAIN_SWAMP  = 6,
    OPX_TERRAIN_DESERT = 7,
};

typedef struct {
    uint32_t seed;
    float    scale;        // noise feature size in tiles (bigger = smoother)
    int      octaves;      // layers of detail, 1 to 8
    float    persistence;  // amplitude falloff per octave, 0..1
    float    waterLevel;   // 0..1; elevations below this are water
    float    edgeFalloff;  // 0..1; pushes map edges toward water to form islands
    int      maxHeight;    // tallest land height in levels (1 to 255)
} OPXTerrainParams;

OPXTerrainParams opx_terrain_default_params(void);

// Fills every tile of `map`: id from elevation band, height in levels, water marked
// OPX_TILE_BLOCKED. The same params always give the same map.
void opx_terrain_generate(OPXTilemap* map, const OPXTerrainParams* params);

#endif // OPXIUM_TERRAIN_H
