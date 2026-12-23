#include "opxium/random.h"
#include "../world/noise.h"
#include <string.h>
#include <time.h>

// PCG32 (pcg-random.org): small, fast and the same everywhere

uint32_t opx_random_u32(OPXRandom* rng) {
    uint64_t old = rng->state;
    rng->state = old * 6364136223846793005ULL + rng->inc;
    uint32_t xorshifted = (uint32_t)(((old >> 18u) ^ old) >> 27u);
    uint32_t rot = (uint32_t)(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((-rot) & 31u));
}

OPXRandom opx_random_make(uint64_t seed) {
    OPXRandom rng = {0, (seed << 1u) | 1u};
    opx_random_u32(&rng);
    rng.state += seed ^ 0x853C49E6748FEA9BULL;
    opx_random_u32(&rng);
    return rng;
}

float opx_random_unit(OPXRandom* rng) {
    return (float)(opx_random_u32(rng) >> 8) * (1.0f / 16777216.0f);
}

float opx_random_float(OPXRandom* rng, float lo, float hi) {
    return lo + (hi - lo) * opx_random_unit(rng);
}

int opx_random_int(OPXRandom* rng, int lo, int hi) {
    if (hi <= lo) return lo;
    uint32_t range = (uint32_t)((int64_t)hi - lo + 1);
    if (range == 0) return (int)opx_random_u32(rng);   // the whole range of int
    // Throws away the few values that would make small numbers more likely
    uint32_t limit = (uint32_t)(-range) % range;
    uint32_t r;
    do { r = opx_random_u32(rng); } while (r < limit);
    return (int)((int64_t)lo + (int64_t)(r % range));
}

bool opx_random_chance(OPXRandom* rng, float probability) {
    return opx_random_unit(rng) < probability;
}

float opx_random_sign(OPXRandom* rng) { return (opx_random_u32(rng) & 1u) ? 1.0f : -1.0f; }

float opx_random_angle(OPXRandom* rng) { return opx_random_unit(rng) * OPX_TAU; }

Vec2 opx_random_direction(OPXRandom* rng) { return vec2_from_angle(opx_random_angle(rng)); }

Vec2 opx_random_in_circle(OPXRandom* rng, Vec2 center, float radius) {
    float r = radius * sqrtf(opx_random_unit(rng));   // the root keeps the middle from getting crowded
    return vec2_add(center, vec2_scale(opx_random_direction(rng), r));
}

Vec2 opx_random_in_rect(OPXRandom* rng, OPXRect rect) {
    return vec2(rect.x + rect.w * opx_random_unit(rng), rect.y + rect.h * opx_random_unit(rng));
}

float opx_random_normal(OPXRandom* rng, float mean, float spread) {
    float u = 1.0f - opx_random_unit(rng);   // (0, 1], so the log is finite
    float v = opx_random_unit(rng);
    return mean + spread * sqrtf(-2.0f * logf(u)) * cosf(OPX_TAU * v);
}

void opx_random_shuffle(OPXRandom* rng, void* items, int count, size_t size) {
    unsigned char* bytes = items;
    unsigned char swap[256];
    for (int i = count - 1; i > 0; i--) {
        int j = opx_random_int(rng, 0, i);
        if (j == i) continue;
        unsigned char *a = bytes + (size_t)i * size, *b = bytes + (size_t)j * size;
        for (size_t done = 0; done < size; done += sizeof(swap)) {
            size_t n = size - done < sizeof(swap) ? size - done : sizeof(swap);
            memcpy(swap, a + done, n);
            memcpy(a + done, b + done, n);
            memcpy(b + done, swap, n);
        }
    }
}

int opx_random_weighted(OPXRandom* rng, const float* weights, int count) {
    float total = 0.0f;
    for (int i = 0; i < count; i++) if (weights[i] > 0.0f) total += weights[i];
    if (total <= 0.0f) return -1;
    float pick = opx_random_unit(rng) * total;
    int last = -1;
    for (int i = 0; i < count; i++) {
        if (weights[i] <= 0.0f) continue;
        last = i;
        if (pick < weights[i]) return i;
        pick -= weights[i];
    }
    return last;   // rounding
}

// ── The shared generator ──────────────────────────────────────────────────────

static OPXRandom shared;
static bool      sharedSeeded;

void opx_rand_seed(uint64_t seed) {
    shared = opx_random_make(seed);
    sharedSeeded = true;
}

OPXRandom* opx_rand_shared(void) {
    if (!sharedSeeded) opx_rand_seed((uint64_t)time(NULL) ^ ((uint64_t)clock() << 32) ^ (uint64_t)(uintptr_t)&shared);
    return &shared;
}

int   opx_rand_int(int lo, int hi)               { return opx_random_int(opx_rand_shared(), lo, hi); }
float opx_rand_float(float lo, float hi)         { return opx_random_float(opx_rand_shared(), lo, hi); }
bool  opx_rand_chance(float probability)         { return opx_random_chance(opx_rand_shared(), probability); }
Vec2  opx_rand_direction(void)                   { return opx_random_direction(opx_rand_shared()); }
Vec2  opx_rand_in_circle(Vec2 center, float radius) { return opx_random_in_circle(opx_rand_shared(), center, radius); }

// ── Noise ─────────────────────────────────────────────────────────────────────

float opx_noise(float x, float y, uint32_t seed) { return opx_noise_value(x, y, seed); }

float opx_noise_detailed(float x, float y, uint32_t seed, int octaves, float scale) {
    return opx_noise_fractal(x, y, seed, octaves < 1 ? 1 : octaves, scale > 0.0f ? scale : 1.0f, 0.5f);
}
