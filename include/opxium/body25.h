#ifndef OPXIUM_BODY25_H
#define OPXIUM_BODY25_H

#include "tilemap.h"

// A character for 2.5D top-down maps: it walks on the tilemap, jumps, falls off ledges and
// lands on tile heights. Gravity pulls along height (z), measured in the same height levels as
// OPXTile.height. For side-view games see platformer.h instead.
//
//   OPXBody25Config cfg = opx_body25_default_config();
//   OPXBody25 hero = opx_body25_make(vec2(40, 40), 0, vec2(5, 5));
//   // every fixed update:
//   hero.velocity = vec2(dirX * speed, dirY * speed);
//   if (jumpPressed) opx_body25_jump(&hero, &cfg, 1.6f);
//   opx_body25_step(&map, &hero, &cfg, dt);

typedef struct {
    Vec2  position;     // world x, y of the centre of the footprint
    float z;            // height of the feet, in levels
    Vec2  velocity;     // horizontal velocity in world units per second; you set this
    float vz;           // vertical velocity in levels per second (up is positive)
    Vec2  halfExtents;  // half the footprint size in world units
    bool  grounded;     // standing on the ground after the last step
    bool  justLanded;   // became grounded during the last step (play a landing sound)
} OPXBody25;

typedef struct {
    float gravity;      // levels per second squared pulling down (default 24)
    float maxFall;      // terminal fall speed in levels per second (default 30)
    float stepHeight;   // tallest ledge that can be walked up without jumping (default 0.6);
                        // it is also how far a drop is stuck to rather than fallen
} OPXBody25Config;

OPXBody25Config opx_body25_default_config(void);
OPXBody25       opx_body25_make(Vec2 position, float z, Vec2 halfExtents);

// Launches the body up so it peaks `heightLevels` above where it left the ground. Does nothing
// unless the body is grounded. Returns true if the jump happened.
bool opx_body25_jump(OPXBody25* body, const OPXBody25Config* cfg, float heightLevels);

// Height of the highest tile under the footprint (what the body would stand on)
float opx_body25_ground_height(const OPXTilemap* map, const OPXBody25* body);

// Advances the body by dt seconds: moves horizontally (sliding along walls, water and cliffs
// taller than the body's reach), applies gravity and lands on the ground.
void opx_body25_step(const OPXTilemap* map, OPXBody25* body, const OPXBody25Config* cfg, float dt);

#endif // OPXIUM_BODY25_H
