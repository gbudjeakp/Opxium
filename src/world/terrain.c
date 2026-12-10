#include "opxium/terrain.h"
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

// Integer hash to [0,1]; identical on every platform
static float lattice(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFFFu) / 16777215.0f;
}

static float fade(float t) { return t * t * (3.0f - 2.0f * t); }

static float value_noise(float x, float y, uint32_t seed) {
    int   x0 = (int)floorf(x), y0 = (int)floorf(y);
    float fx = fade(x - (float)x0), fy = fade(y - (float)y0);
    float a = lattice(x0, y0, seed),     b = lattice(x0 + 1, y0, seed);
    float c = lattice(x0, y0 + 1, seed), d = lattice(x0 + 1, y0 + 1, seed);
    float top = a + (b - a) * fx;
    float bottom = c + (d - c) * fx;
    return top + (bottom - top) * fy;
}

static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

static float elevation(const OPXTerrainParams* p, int octaves, float scale, int x, int y) {
    float sum = 0.0f, amplitude = 1.0f, total = 0.0f, frequency = 1.0f / scale;
    for (int o = 0; o < octaves; o++) {
        sum += value_noise((float)x * frequency, (float)y * frequency, p->seed + (uint32_t)o * 101u) * amplitude;
        total += amplitude;
        amplitude *= p->persistence;
        frequency *= 2.0f;
    }
    return sum / total;
}

void opx_terrain_generate(OPXTilemap* map, const OPXTerrainParams* params) {
    OPXTerrainParams p = params ? *params : opx_terrain_default_params();
    int   octaves = p.octaves < 1 ? 1 : (p.octaves > 8 ? 8 : p.octaves);
    float scale = p.scale < 1.0f ? 1.0f : p.scale;
    int   maxHeight = p.maxHeight < 1 ? 1 : (p.maxHeight > 255 ? 255 : p.maxHeight);
    float water = clamp01(p.waterLevel);
    float falloff = clamp01(p.edgeFalloff);

    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            float e = elevation(&p, octaves, scale, x, y);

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
