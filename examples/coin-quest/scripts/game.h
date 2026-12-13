#ifndef GAME_H
#define GAME_H

#include "opxium/opxium.h"

// ── Components: small structs of data that entities carry ─────────────────────

typedef struct {
    Vec3 position;       // world position: x and y along the ground, z is height in levels
} Transform;

typedef struct {
    OPXArtPlayer anim;   // which clip is playing, and how far along it is
} TileSprite;

// Entities with these have no data; they are tags that say what the entity is
typedef struct { int unused; } Coin;
typedef struct { int unused; } Flag;

// ── The hero ──────────────────────────────────────────────────────────────────

typedef struct {
    // One body for each mode; the scene decides which one is used
    OPXBody25       body25;      // top-down 2.5D: walks, jumps in height
    OPXPlatformBody platform;    // side view: runs, jumps under gravity
    OPXArtPlayer    anim;
    bool            facingLeft;
} Hero;

// What the player asked for. Input is read once per frame but the hero moves in fixed steps,
// so presses are remembered here until a step uses them.
typedef struct {
    float moveX, moveY;
    bool  jumpPressed;
    bool  jumpReleased;
    bool  dropPressed;
} Intent;

// ── Everything the game keeps between frames ──────────────────────────────────

typedef struct {
    OPXArt*          tiles;
    OPXArt*          characters;
    OPXSoundHandle   coinSound, jumpSound, landSound, winSound;

    OPXComponentID   cTransform, cTileSprite, cCoin, cFlag;

    Hero   hero;
    Vec2   spawn;           // where the hero starts, so it can respawn after falling
    Intent intent;
    int    score;
    bool   changingScene;   // a scene change is queued; ignore the flag until it happens
} Game;

// Sets everything up: assets, components, systems, scene spawners. Returns false on failure.
bool game_start(OpxiumEngine* engine, void* userData);

// Tells the engine about the two levels: levels.c
void levels_register(OpxiumEngine* engine);

// Engine callbacks (see main.c)
void game_update(OpxiumEngine* engine, float dt, void* userData);        // once per frame
void game_fixed_update(OpxiumEngine* engine, float dt, void* userData);  // at a constant step
void game_draw(OpxiumEngine* engine, float dt, void* userData);          // submit sprites

// Number of coins still in the current scene
int game_coins_left(Game* game, OpxiumEngine* engine);

// Per-mode hero movement, called from game_fixed_update
void island_step(Game* game, OpxiumEngine* engine, float dt);   // island.c
void tower_step(Game* game, OpxiumEngine* engine, float dt);    // tower.c

// Hero position in world units. `feet` is where it stands (used for drawing); `center` is the
// middle of its body (used for touching things).
Vec3 hero_feet(const Game* game, const OpxiumEngine* engine);
Vec3 hero_center(const Game* game, const OpxiumEngine* engine);

#endif // GAME_H
