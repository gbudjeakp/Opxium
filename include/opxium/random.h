#ifndef OPXIUM_RANDOM_H
#define OPXIUM_RANDOM_H

#include "math.h"
#include <stddef.h>
#include <stdint.h>

// Random numbers and smooth noise.
//
// The quick way needs no setup:
//
//   int   damage = opx_rand_int(3, 6);          // 3, 4, 5 or 6
//   float angle  = opx_rand_float(0, OPX_TAU);
//   if (opx_rand_chance(0.1f)) drop_gem();       // one time in ten
//
// For things that must come out the same every time (a level made from a seed, a replay), keep a
// generator of your own; two made with the same seed give the same numbers on every computer:
//
//   OPXRandom rng = opx_random_make(1234);
//   int x = opx_random_int(&rng, 0, map.width - 1);

typedef struct { uint64_t state, inc; } OPXRandom;

OPXRandom opx_random_make(uint64_t seed);
uint32_t  opx_random_u32(OPXRandom* rng);
float     opx_random_unit(OPXRandom* rng);                     // 0 up to (not including) 1
float     opx_random_float(OPXRandom* rng, float lo, float hi); // lo up to hi
int       opx_random_int(OPXRandom* rng, int lo, int hi);       // lo to hi, both included
bool      opx_random_chance(OPXRandom* rng, float probability); // true this part of the time (0 to 1)
float     opx_random_sign(OPXRandom* rng);                      // -1 or 1
float     opx_random_angle(OPXRandom* rng);                     // 0 up to OPX_TAU radians
Vec2      opx_random_direction(OPXRandom* rng);                 // one unit long, any way
Vec2      opx_random_in_circle(OPXRandom* rng, Vec2 center, float radius);   // spread evenly
Vec2      opx_random_in_rect(OPXRandom* rng, OPXRect rect);
// Mostly near `mean`: about two in three within `spread` of it (a bell curve)
float     opx_random_normal(OPXRandom* rng, float mean, float spread);
// Puts `count` items of `size` bytes each in a random order
void      opx_random_shuffle(OPXRandom* rng, void* items, int count, size_t size);
// An index from 0 to count - 1, each as likely as its weight: {70, 25, 5} gives 0 most of the time.
// -1 if no weight is above 0.
int       opx_random_weighted(OPXRandom* rng, const float* weights, int count);

// ── The shared generator ──────────────────────────────────────────────────────
// Different every run unless you call opx_rand_seed.

void      opx_rand_seed(uint64_t seed);
OPXRandom* opx_rand_shared(void);   // for the opx_random_ functions above
int       opx_rand_int(int lo, int hi);
float     opx_rand_float(float lo, float hi);
bool      opx_rand_chance(float probability);
Vec2      opx_rand_direction(void);
Vec2      opx_rand_in_circle(Vec2 center, float radius);

// ── Noise ─────────────────────────────────────────────────────────────────────
// Numbers that change smoothly from place to place: hills, clouds, a torch that flickers
// (opx_noise(time * 5, 0, seed)). The same on every computer.

// 0 to 1. Whole-number steps of x and y are about one bump apart.
float opx_noise(float x, float y, uint32_t seed);
// Several layers of it, for more detail: `scale` is how far apart the big bumps are, `octaves` how
// many finer layers are added (try 4). 0 to 1.
float opx_noise_detailed(float x, float y, uint32_t seed, int octaves, float scale);

#endif // OPXIUM_RANDOM_H
