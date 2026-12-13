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
//
// Ladders: set OPX_TILE_LADDER on a raised tile and its sides can be climbed. Walk into one to go
// up, and off its top to go down; on the ladder, towards it is up and away from it is down. There
// is nothing else to call.

// A platform that travels between two places and carries whoever stands on it: a lift, a ferry
// over water, or both at once. Bodies pass through it from below and from the sides, so it never
// squashes anyone. Where it is, a body can also be over OPX_TILE_BLOCKED tiles that are not higher
// than itself, such as water; give the walls along its route a height.
//
//   OPXMovingPlatform25 ferry = opx_moving_platform25_make(vec3(200, 80, 0), vec3(320, 80, 0), vec2(16, 12), 4);
//   // every fixed update: move the platforms first, then the bodies
//   opx_moving_platform25_step(&ferry, dt);
//   opx_body25_step_on(&map, &hero, &cfg, &ferry, 1, dt);
typedef struct {
    Vec2  position;     // centre
    float z;            // height of the top, in levels
    Vec2  halfExtents;
    Vec3  from, to;     // the two ends of the trip: x and y in world units, z in levels
    float tripTime;     // seconds from one end to the other
    float waitTime;     // seconds to rest at each end (default 1)

    Vec3  moved;        // how far it went during the last step
    float along;        // 0 at `from`, 1 at `to`
    float waiting;      // seconds of rest left
    bool  returning;    // on the way back to `from`
} OPXMovingPlatform25;

// Starts at `from`, heading for `to`
OPXMovingPlatform25 opx_moving_platform25_make(Vec3 from, Vec3 to, Vec2 halfExtents, float tripTime);
void opx_moving_platform25_step(OPXMovingPlatform25* platform, float dt);

typedef struct {
    Vec2  position;     // world x, y of the centre of the footprint
    float z;            // height of the feet, in levels
    Vec2  velocity;     // horizontal velocity in world units per second; you set this
    float vz;           // vertical velocity in levels per second (up is positive)
    Vec2  halfExtents;  // half the footprint size in world units
    bool  grounded;     // standing on the ground after the last step
    bool  justLanded;   // became grounded during the last step (play a landing sound)
    bool  climbing;     // holding on to a ladder; gravity is off
    Vec2  ladder;       // while climbing: which way the ladder is, for example (0,-1) is north
    float ladderTimer;  // seconds left before a ladder can be grabbed again after jumping off
    const OPXMovingPlatform25* platform;   // the one being stood on, or jumped from; or NULL
} OPXBody25;

typedef struct {
    float gravity;      // levels per second squared pulling down (default 24)
    float maxFall;      // terminal fall speed in levels per second (default 30)
    float stepHeight;   // tallest ledge that can be walked up without jumping (default 0.6);
                        // it is also how far a drop is stuck to rather than fallen
    float climbSpeed;   // levels per second on a ladder (default 4)
} OPXBody25Config;

OPXBody25Config opx_body25_default_config(void);
OPXBody25       opx_body25_make(Vec2 position, float z, Vec2 halfExtents);

// Launches the body up so it peaks `heightLevels` above where it left the ground. Does nothing
// unless the body is grounded or on a ladder. Returns true if the jump happened.
bool opx_body25_jump(OPXBody25* body, const OPXBody25Config* cfg, float heightLevels);

// Height of the highest tile under the footprint (what the body would stand on)
float opx_body25_ground_height(const OPXTilemap* map, const OPXBody25* body);

// Advances the body by dt seconds: moves horizontally (sliding along walls, water and cliffs
// taller than the body's reach), climbs, applies gravity and lands on the ground.
void opx_body25_step(const OPXTilemap* map, OPXBody25* body, const OPXBody25Config* cfg, float dt);

// The same, with moving platforms to stand on. Keep them in one array that does not move in memory.
void opx_body25_step_on(const OPXTilemap* map, OPXBody25* body, const OPXBody25Config* cfg,
                        const OPXMovingPlatform25* platforms, int platformCount, float dt);

#endif // OPXIUM_BODY25_H
