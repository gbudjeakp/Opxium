#ifndef OPXIUM_PLATFORMER_H
#define OPXIUM_PLATFORMER_H

#include "tilemap.h"

// A character for 2D side-view maps: it runs, jumps and falls under gravity and collides with
// the tilemap. World X grows to the right and Y grows DOWN (tilemap rows go down the screen),
// so gravity is positive Y. The tile height field is not used.
//
// Tile flags: OPX_TILE_BLOCKED tiles are solid; OPX_TILE_ONEWAY tiles are platforms you can
// jump up through and stand on. Outside the map the left, right and top are walls and the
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

typedef struct {
    Vec2  position;       // centre of the collision box
    Vec2  velocity;       // world units per second; set velocity.x yourself to run
    Vec2  halfExtents;    // half the box size

    // Contacts from the last step
    bool  grounded;       // standing on something
    bool  hitCeiling;
    bool  hitWallLeft, hitWallRight;
    bool  justLanded;     // became grounded during the last step
    bool  justJumped;     // a jump started during the last step (play a sound)

    // Timers that make jumping feel fair; managed by the step function
    float coyoteTimer;    // seconds left in which a jump still works after walking off an edge
    float jumpBuffer;     // seconds left of a jump press that is waiting for the ground
    float dropTimer;      // seconds left during which one-way platforms are ignored
} OPXPlatformBody;

typedef struct {
    float gravity;         // downward acceleration in world units per second squared
    float maxFallSpeed;    // terminal velocity
    float jumpHeight;      // how high a full jump goes, in world units
    float coyoteTime;      // grace period after leaving a ledge (default 0.1 s)
    float jumpBufferTime;  // how early a jump press is remembered before landing (default 0.1 s)
    float jumpCutFactor;   // velocity multiplier when jump is released early (default 0.5)
} OPXPlatformConfig;

// Sensible defaults for a map with this tile size: 60 tiles/s^2 gravity, 3.5 tile jump.
OPXPlatformConfig opx_platformer_default_config(float tileSize);
OPXPlatformBody   opx_platformer_make(Vec2 position, Vec2 halfExtents);

// Call when the jump button goes down. The jump starts as soon as the body is grounded (or
// within the coyote time), which may be this very step.
void opx_platformer_press_jump(OPXPlatformBody* body, const OPXPlatformConfig* cfg);

// Call when the jump button is let go: a rising body is slowed so a short tap gives a short hop
void opx_platformer_release_jump(OPXPlatformBody* body, const OPXPlatformConfig* cfg);

// Falls through the one-way platform being stood on
void opx_platformer_drop_down(OPXPlatformBody* body);

// True once the body has fallen below the last row of the map
bool opx_platformer_below_map(const OPXTilemap* map, const OPXPlatformBody* body);

// Advances the body by dt seconds: jump handling, gravity, then movement with collision.
// Fast bodies are moved in small steps so they cannot pass through thin floors.
void opx_platformer_step(const OPXTilemap* map, OPXPlatformBody* body, const OPXPlatformConfig* cfg, float dt);

#endif // OPXIUM_PLATFORMER_H
