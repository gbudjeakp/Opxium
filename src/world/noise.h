#ifndef OPXIUM_NOISE_H
#define OPXIUM_NOISE_H

// Seeded noise and random numbers shared by the map generators. Integer hashing keeps the results
// identical on every platform. Internal to the engine.

#include <math.h>
#include <stdint.h>

// Integer hash to [0,1]
static inline float opx_noise_lattice(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return (float)(h & 0xFFFFFFu) / 16777215.0f;
}

static inline float opx_noise_fade(float t) { return t * t * (3.0f - 2.0f * t); }

// Smooth noise in [0,1]
static inline float opx_noise_value(float x, float y, uint32_t seed) {
    int   x0 = (int)floorf(x), y0 = (int)floorf(y);
    float fx = opx_noise_fade(x - (float)x0), fy = opx_noise_fade(y - (float)y0);
    float a = opx_noise_lattice(x0, y0, seed),     b = opx_noise_lattice(x0 + 1, y0, seed);
    float c = opx_noise_lattice(x0, y0 + 1, seed), d = opx_noise_lattice(x0 + 1, y0 + 1, seed);
    float top = a + (b - a) * fx;
    float bottom = c + (d - c) * fx;
    return top + (bottom - top) * fy;
}

// Several layers of noise, each `persistence` as strong and twice as fine as the one before
static inline float opx_noise_fractal(float x, float y, uint32_t seed, int octaves, float scale, float persistence) {
    float sum = 0.0f, amplitude = 1.0f, total = 0.0f, frequency = 1.0f / scale;
    for (int o = 0; o < octaves; o++) {
        sum += opx_noise_value(x * frequency, y * frequency, seed + (uint32_t)o * 101u) * amplitude;
        total += amplitude;
        amplitude *= persistence;
        frequency *= 2.0f;
    }
    return sum / total;
}

// splitmix32: small, fast and good enough for placing things
static inline uint32_t opx_random_next(uint32_t* state) {
    uint32_t z = (*state += 0x9E3779B9u);
    z = (z ^ (z >> 16)) * 0x21F0AAADu;
    z = (z ^ (z >> 15)) * 0x735A2D97u;
    return z ^ (z >> 15);
}

// Whole number from lo to hi, both included
static inline int opx_random_range(uint32_t* state, int lo, int hi) {
    return hi <= lo ? lo : lo + (int)(opx_random_next(state) % (uint32_t)(hi - lo + 1));
}

#endif // OPXIUM_NOISE_H
