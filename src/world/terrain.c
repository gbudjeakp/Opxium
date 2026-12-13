#include "opxium/terrain.h"
#include "noise.h"
#include <math.h>

OPXTerrainParams opx_terrain_default_params(void) {
    return (OPXTerrainParams){
        .seed        = 1,
        .scale       = 16.0f,
        .octaves     = 4,
        .persistence = 0.5f,
        .waterLevel  = 0.38f,
        .edgeFalloff = 0.6f,
        .maxHeight   = 6,
    };
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

void opx_terrain_generate(OPXTilemap* map, const OPXTerrainParams* params) {
    OPXTerrainParams p = params ? *params : opx_terrain_default_params();
    int   octaves = p.octaves < 1 ? 1 : (p.octaves > 8 ? 8 : p.octaves);
    float scale = p.scale < 1.0f ? 1.0f : p.scale;
    int   maxHeight = p.maxHeight < 1 ? 1 : (p.maxHeight > 255 ? 255 : p.maxHeight);
    float water = clamp01(p.waterLevel);
    float falloff = clamp01(p.edgeFalloff);

    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            float e = opx_noise_fractal((float)x, (float)y, p.seed, octaves, scale, p.persistence);

            // Distance from the centre, 0 in the middle and 1 at the edge
            float nx = 2.0f * ((float)x + 0.5f) / (float)map->width - 1.0f;
            float ny = 2.0f * ((float)y + 0.5f) / (float)map->height - 1.0f;
            float d = fmaxf(fabsf(nx), fabsf(ny));
            e = clamp01(e - falloff * powf(d, 3.0f));

            OPXTile* tile = opx_tilemap_at(map, x, y);
            if (e < water) {
                tile->id     = OPX_TERRAIN_WATER;
                tile->height = 0;
                tile->flags  = OPX_TILE_BLOCKED;
                continue;
            }

            float t = (e - water) / (1.0f - water); // 0..1 above the waterline
            tile->id = t < 0.1f ? OPX_TERRAIN_SAND
                     : t < 0.55f ? OPX_TERRAIN_GRASS
                     : t < 0.8f ? OPX_TERRAIN_ROCK
                                : OPX_TERRAIN_SNOW;
            tile->height = (uint8_t)(t * (float)maxHeight + 0.5f);
            tile->flags  = 0;
        }
    }
}
