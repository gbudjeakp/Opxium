#ifndef OPXIUM_MOVERS_H
#define OPXIUM_MOVERS_H

#include "tilemap.h"
#include "shape2d.h"
#include "physics.h"

// Ready-made moving things for a tilemap. Make one, set what it wants, step it every fixed update.
// World X grows right and Y grows down, like the map. Pass NULL as the map for open space.
//
//   Bullets, arrows, fireballs       OPXProjectile  opx_projectile_bullet
//   Grenades, balls, bouncing loot   OPXProjectile  opx_projectile_ball
//   Top-down heroes and enemies      OPXMover       speeds up, slows down, dashes, is knocked back
//   Doors, checkpoints, danger zones OPXArea        says when something comes in and goes out
//   Crowds that must not overlap     opx_push_out, opx_push_apart, opx_separate_all
//
// Side-view heroes are in platformer.h, top-down ones with height in body25.h, and things that
// tumble and stack in physics.h.

// ── Projectiles ───────────────────────────────────────────────────────────────

typedef struct {
    Vec2  position;       // centre
    Vec2  velocity;       // world units per second
    float radius;         // half the size of its square box
    float gravity;        // pull down in world units per second squared; 0 flies straight
    float bounce;         // speed kept when it hits a wall: 0 stops dead, 1 keeps all of it
    float friction;       // speed along the surface lost at each bounce, and while rolling (0 to 1)
    float drag;           // speed lost to the air each second (0 to 1)
    bool  dieOnHit;       // a bullet: gone when it touches a wall
    int   maxBounces;     // gone after this many; 0 = no limit
    float lifetime;       // gone after this many seconds; 0 = no limit
    bool  onewayFloors;   // lands on OPX_TILE_ONEWAY tiles when falling

    // What happened
    bool  alive;
    bool  resting;        // lying still on the ground
    bool  hit;            // touched a wall during the last step
    Vec2  hitNormal;      // which way the wall it touched faces
    int   bounces;
    float age;            // seconds
} OPXProjectile;

// Flies straight and is gone when it hits something
OPXProjectile opx_projectile_bullet(Vec2 position, Vec2 velocity, float radius);
// Falls, bounces (`bounce` 0 to 1) and comes to rest
OPXProjectile opx_projectile_ball(Vec2 position, Vec2 velocity, float radius, float gravity, float bounce);
// Moves it, bounces it and ages it. Returns whether it is still alive.
bool opx_projectile_step(const OPXTilemap* map, OPXProjectile* p, float dt);

// ── Top-down mover ────────────────────────────────────────────────────────────
// For a character seen from above on a flat map. Give it the way to go each step; it speeds up,
// slows down and slides along walls.
//
//   OPXMover hero = opx_mover_make(start, vec2(5, 5), 80);
//   // every fixed update:
//   opx_mover_step(&map, &hero, opx_axis2(in, "move_x", "move_y"), dt);
//   if (dashPressed) opx_mover_dash(&hero, hero.facing, 260, 0.15f);

typedef struct {
    Vec2  position, velocity, halfExtents;
    float maxSpeed;       // world units per second
    float acceleration;   // world units per second squared to get up to speed; 0 = at once
    float friction;       // the same for stopping when there is no way to go; 0 = at once
    float stepHeight;     // tallest rise in tile height it walks up (default: any)

    Vec2  push;           // a knock that dies away (see opx_mover_knockback)
    float pushDecay;      // how fast it dies away (default 8)
    Vec2  dashVelocity;
    float dashTime;       // seconds of dash left

    // What happened
    Vec2  facing;         // the last way it went, one unit long; (0, 1) to start with
    bool  moving;
    bool  hitWall;
} OPXMover;

OPXMover opx_mover_make(Vec2 position, Vec2 halfExtents, float maxSpeed);
// `direction` is where the player or AI wants to go; longer than 1 counts as 1, so diagonals are
// not faster
void opx_mover_step(const OPXTilemap* map, OPXMover* m, Vec2 direction, float dt);
// A burst of speed that ignores the direction for a moment
void opx_mover_dash(OPXMover* m, Vec2 direction, float speed, float seconds);
bool opx_mover_dashing(const OPXMover* m);
// A push from a hit or an explosion
void opx_mover_knockback(OPXMover* m, Vec2 velocity);

// ── Areas ─────────────────────────────────────────────────────────────────────
// A place that knows when something comes in and goes out: a door, a checkpoint, a pressure plate,
// water that slows you down.
//
//   OPXArea door = opx_area_rect(opx_rect(320, 96, 16, 32));
//   // every step:
//   opx_area_update(&door, heroShape, hero.position, dt);
//   if (door.entered) opx_scene_change(engine, "cave");

typedef struct {
    OPXShape2D shape;
    Vec2       position;
    bool       inside;    // something is in it now
    bool       entered;   // it came in during the last update
    bool       exited;    // it left during the last update
    float      time;      // seconds it has been inside
} OPXArea;

OPXArea opx_area_rect(OPXRect rect);
OPXArea opx_area_circle(Vec2 center, float radius);
// Checks one thing against the area. Returns `inside`.
bool    opx_area_update(OPXArea* area, OPXShape2D who, Vec2 position, float dt);

// ── Keeping things apart ──────────────────────────────────────────────────────

// Moves a out of b, which stays where it is (a wall, a boulder). True if they overlapped.
bool opx_push_out(OPXShape2D a, Vec2* positionA, OPXShape2D b, Vec2 positionB);
// Moves both apart, half the way each (two enemies bumping). True if they overlapped.
bool opx_push_apart(OPXShape2D a, Vec2* positionA, OPXShape2D b, Vec2* positionB);
// Pushes a crowd of things with the same shape apart, so a horde spreads out instead of piling up
// on one spot. Fine for a few hundred.
void opx_separate_all(OPXShape2D shape, Vec2* positions, int count);

// ── Rigid bodies on a tilemap ─────────────────────────────────────────────────
// Rigid bodies (physics.h) have Y up and sizes in metres; maps have Y down and sizes in pixels.
// These put the map's walls into the physics world and carry positions between the two, so crates
// and balls can tumble about a level.
//
//   opx_physics_add_tilemap(&engine->physics, &map, 1.0f);     // one tile is one metre
//   uint32_t crate = opx_physics_box2d(&engine->physics, opx_physics_from_map(&map, spot, 1), vec2(1, 1), 1);
//   // when drawing:
//   Vec2 where = opx_physics_to_map(&map, opx_physics_position2d(&engine->physics, crate), 1);

// Adds a static box for every run of OPX_TILE_BLOCKED tiles in a row, and returns how many. Call
// it again after the map changes only into a fresh physics world.
int  opx_physics_add_tilemap(OPXPhysicsWorld* world, const OPXTilemap* map, float metresPerTile);
Vec2 opx_physics_from_map(const OPXTilemap* map, Vec2 mapPosition, float metresPerTile);
Vec2 opx_physics_to_map(const OPXTilemap* map, Vec2 physicsPosition, float metresPerTile);

#endif // OPXIUM_MOVERS_H
