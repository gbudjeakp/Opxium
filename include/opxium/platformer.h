#ifndef OPXIUM_PLATFORMER_H
#define OPXIUM_PLATFORMER_H

#include "tilemap.h"

// A character for 2D side-view maps: it runs, jumps and falls under gravity and collides with
// the tilemap. World X grows to the right and Y grows DOWN (tilemap rows go down the screen),
// so gravity is positive Y. The tile height field is not used.
//
// Tile flags:
//   OPX_TILE_BLOCKED      solid
//   OPX_TILE_ONEWAY       a platform you can jump up through and stand on
//   OPX_TILE_SLOPE_UP     "/" and OPX_TILE_SLOPE_DOWN "\": ramps one tile high. Add _LOW and _HIGH for
//                         the two halves of a gentle one, two tiles long. The middle of the body's
//                         bottom edge follows the surface. Put solid ground under them and at their
//                         high end
//   OPX_TILE_LADDER       climb by setting body.climb; standing on the top tile works like ONEWAY
// Outside the map the left, right and top are walls and the
// bottom is open: a body that falls past the last row keeps falling, so your game can notice
// (opx_platformer_below_map) and respawn it.
//
//   OPXPlatformConfig cfg = opx_platformer_default_config(map.tileSize);
//   OPXPlatformBody hero  = opx_platformer_make(vec2(40, 40), vec2(5, 7));
//   // every fixed update:
//   hero.velocity.x = dirX * runSpeed;
//   if (jumpPressed)  opx_platformer_press_jump(&hero, &cfg);
//   if (jumpReleased) opx_platformer_release_jump(&hero);
//   opx_platformer_step(&map, &hero, &cfg, dt);

// A platform that slides back and forth between two points and carries whoever stands on it. It can
// be stood on from above and jumped up through, so it never squashes anyone.
//
//   OPXMovingPlatform lifts[2] = { opx_moving_platform_make(a, b, vec2(24, 4), 40), ... };
//   // every fixed update: move the platforms first, then the bodies
//   for (int i = 0; i < 2; i++) opx_moving_platform_step(&lifts[i], dt);
//   opx_platformer_step_on(&map, &hero, &cfg, lifts, 2, dt);
typedef struct {
    Vec2  position;       // centre
    Vec2  halfExtents;
    Vec2  from, to;       // the two ends of the trip
    float speed;          // world units per second
    float waitTime;       // seconds to rest at each end (default 0.5)

    Vec2  moved;          // how far it went during the last step
    float waiting;        // seconds of rest left
    bool  returning;      // on the way back to `from`
} OPXMovingPlatform;

// Starts at `from`, heading for `to`
OPXMovingPlatform opx_moving_platform_make(Vec2 from, Vec2 to, Vec2 halfExtents, float speed);
void opx_moving_platform_step(OPXMovingPlatform* platform, float dt);

typedef struct {
    Vec2  position;       // centre of the collision box
    Vec2  velocity;       // world units per second; set velocity.x yourself to run
    Vec2  halfExtents;    // half the box size
    float climb;          // -1 to climb up, 1 down, 0 to hang on; set it like velocity.x. Ignored
                          // away from ladders

    // Contacts from the last step
    bool  grounded;       // standing on something
    bool  hitCeiling;
    bool  hitWallLeft, hitWallRight;
    bool  justLanded;     // became grounded during the last step
    bool  justJumped;     // a jump started during the last step (play a sound)
    bool  onSlope;        // standing on a slope
    bool  climbing;       // holding on to a ladder; gravity is off
    const OPXMovingPlatform* platform;  // the moving platform being stood on, or NULL

    // Timers that make jumping feel fair; managed by the step function
    float coyoteTimer;    // seconds left in which a jump still works after walking off an edge
    float jumpBuffer;     // seconds left of a jump press that is waiting for the ground
    float dropTimer;      // seconds left during which one-way platforms are ignored
    float ladderTimer;    // seconds left before a ladder can be grabbed again after jumping off
} OPXPlatformBody;

typedef struct {
    float gravity;         // downward acceleration in world units per second squared
    float maxFallSpeed;    // terminal velocity
    float jumpHeight;      // how high a full jump goes, in world units
    float coyoteTime;      // grace period after leaving a ledge (default 0.1 s)
    float jumpBufferTime;  // how early a jump press is remembered before landing (default 0.1 s)
    float jumpCutFactor;   // velocity multiplier when jump is released early (default 0.5)
    float climbSpeed;      // speed on ladders, in world units per second
} OPXPlatformConfig;

// Sensible defaults for a map with this tile size: 60 tiles/s^2 gravity, 3.5 tile jump,
// 5 tiles/s climbing.
OPXPlatformConfig opx_platformer_default_config(float tileSize);
OPXPlatformBody   opx_platformer_make(Vec2 position, Vec2 halfExtents);

// Call when the jump button goes down. The jump starts as soon as the body is grounded (or
// within the coyote time), which may be this very step.
void opx_platformer_press_jump(OPXPlatformBody* body, const OPXPlatformConfig* cfg);

// Call when the jump button is let go: a rising body is slowed so a short tap gives a short hop
void opx_platformer_release_jump(OPXPlatformBody* body, const OPXPlatformConfig* cfg);

// Falls through the one-way platform, ladder top or moving platform being stood on
void opx_platformer_drop_down(OPXPlatformBody* body);

// True once the body has fallen below the last row of the map
bool opx_platformer_below_map(const OPXTilemap* map, const OPXPlatformBody* body);

// Runs with a little weight instead of starting and stopping at once: speeds velocity.x up towards
// direction * speed (direction -1 to 1) by `acceleration` world units per second squared, and slows
// it the same way. Instead of setting velocity.x yourself. Call it before opx_platformer_step.
void opx_platformer_run(OPXPlatformBody* body, float direction, float speed, float acceleration, float dt);

// Throws the body up so it rises `height` world units: a spring, a trampoline, a stomp on an enemy
void opx_platformer_bounce(OPXPlatformBody* body, const OPXPlatformConfig* cfg, float height);

// True if the body came down on top of the box (centre, half size), as when jumping on an enemy:
// it is falling and its feet are in the top part of the box
bool opx_platformer_stomps(const OPXPlatformBody* body, Vec2 position, Vec2 halfExtents);

// Advances the body by dt seconds: jump handling, gravity, then movement with collision.
// Fast bodies are moved in small steps so they cannot pass through thin floors.
void opx_platformer_step(const OPXTilemap* map, OPXPlatformBody* body, const OPXPlatformConfig* cfg, float dt);

// The same, with moving platforms to stand on. Keep them in one array that does not move in memory.
void opx_platformer_step_on(const OPXTilemap* map, OPXPlatformBody* body, const OPXPlatformConfig* cfg,
                            const OPXMovingPlatform* platforms, int platformCount, float dt);

#endif // OPXIUM_PLATFORMER_H
