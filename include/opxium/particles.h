#ifndef OPXIUM_PARTICLES_H
#define OPXIUM_PARTICLES_H

#include "camera.h"
#include "sprite_renderer.h"
#include "tilemap.h"
#include "art.h"

// Dust, sparks, rain, smoke: many small things that live for a moment. A style says what one kind
// looks like and how it moves, and a burst throws some of them into the world.
//
//     static const OPXParticleStyle SPARKS = {
//         .life = {0.2f, 0.5f}, .speed = {40, 120}, .spread = 2 * OPX_PI,
//         .rise = {2, 8}, .gravity = 24, .lands = true, .bounce = 0.4f,
//         .size = {1, 2}, .from = {255, 240, 160, 255}, .to = {255, 90, 20, 0}, .glow = true,
//     };
//
//     opx_particles_create(&game->particles, 2000);                          // once
//     opx_particles_burst(&game->particles, &SPARKS, vec3(x, y, 1), 30);     // when something hits
//     opx_particles_update(&game->particles, dt);                            // every frame
//     opx_particles_draw(&game->particles, &engine->sprites, &engine->camera);   // in draw
//
// Everything left out of a style is 0, and 0 always means something sensible. The style is copied,
// so you can change one on the stack (its angle, for example) and throw it away after the burst.

#define OPX_PARTICLE_PULLS 8

// Each particle gets a random value between the two. {3, 3} is always 3, and so is {3}.
typedef struct { float min, max; } OPXRange;

typedef struct OPXParticleStyle {
    // Moving. Distances are in world units and heights in levels, as in camera.h
    OPXRange life;        // seconds; 0 = 1 second
    OPXRange speed;       // along the ground (or the screen, in side view), per second
    float    angle;       // which way, in radians: 0 is right and OPX_PI / 2 is down the map
    float    spread;      // how wide the fan around `angle` is; 2 * OPX_PI is every way
    OPXRange rise;        // speed upwards, in levels per second
    float    gravity;     // pulls the height down, in levels per second squared
    Vec2     push;        // pulls along the world's x and y: wind, or gravity in side view (0, 300)
    float    drag;        // slows it down: 0 not at all, 5 quickly
    Vec3     area;        // starts anywhere in a box this far to each side of the place given
    bool     lands;       // stops at the ground instead of falling through it
    float    bounce;      // how much speed it keeps when it lands: 0 stays there, 0.5 half
    bool     hits;        // walls stop it, and it bounces off them: tiles of the map (below) that are
                          // OPX_TILE_BLOCKED, or ground higher than where it is
    bool     dies;        // landing or hitting a wall is its end
    float    pulled;      // how much opx_particles_pull moves it: 0 not at all, 1 fully, -1 away
    // What it throws when its life ends, wherever that is: a firework, a splash. That style has to stay
    // around (static const). It may have one of its own.
    const struct OPXParticleStyle* then;
    int      thenCount;

    // Looking
    OPXRange size;        // pixels across, before the camera's zoom; 0 = 1, or the size of the art
    float    grow;        // how many times its first size it ends with; 0 shrinks to nothing, 1 stays
    uint8_t  from[4];     // colour at the start, RGBA; left out = white
    uint8_t  to[4];       // colour at the end; left out = `from`, faded away
    float    fadeIn;      // the part of its life in which it appears, 0 to 1; 0 = at once
    OPXRange turn;        // starts turned this much, in radians
    OPXRange spin;        // radians per second
    float    streak;      // drawn as a line as long as it travels in this many seconds (rain, sparks)
    bool     glow;        // adds light to what is behind it
    bool     overlay;     // over everything, instead of in front of or behind things by depth
    OPXArt*  art;         // a picture instead of a square; its frames play once over the life
    OPXShaderHandle shader;
} OPXParticleStyle;

typedef struct {
    OPXParticleStyle style;
    Vec3  position, velocity;   // z is height
    float age, life;
    float size;
    float rotation, spin;
} OPXParticle;

typedef struct {
    OPXParticle* items;         // the oldest first
    int          count, capacity;
    uint32_t     seed;          // change it for other random numbers; the same seed repeats exactly
    const OPXTilemap* map;      // what `lands` and `hits` are about; NULL = flat, at height 0, no walls
    struct { Vec3 at; float strength, reach; } pulls[OPX_PARTICLE_PULLS];
    int          pullCount;
    struct { const OPXParticleStyle* then; int count; Vec3 at; }* ends;   // of the last update
    int          endCount, endCapacity;
} OPXParticles;

// Room for `capacity` particles at once. False if there is no memory for them.
bool opx_particles_create(OPXParticles* particles, int capacity);
void opx_particles_destroy(OPXParticles* particles);

// Removes them all, for example when the level changes
void opx_particles_clear(OPXParticles* particles);

// Throws `count` at once. When there is no room left the rest are left out. Returns how many fit.
int opx_particles_burst(OPXParticles* particles, const OPXParticleStyle* style, Vec3 at, int count);

// One, going exactly this way. False if there is no room.
bool opx_particles_throw(OPXParticles* particles, const OPXParticleStyle* style, Vec3 at, Vec3 velocity);

// Something that draws them in, until the next update: a magnet, a black hole. `strength` is how much
// faster they get each second, less further away and nothing from `reach` on. Up to OPX_PARTICLE_PULLS
// of them; for styles that have `pulled`.
void opx_particles_pull(OPXParticles* particles, Vec3 at, float strength, float reach);

// Keeps throwing them, `perSecond` at any frame rate. Call it every frame while it should go on.
// `owed` is a float of yours that starts at 0 and remembers the part that was not whole yet.
void opx_particles_stream(OPXParticles* particles, const OPXParticleStyle* style, Vec3 at,
                          float perSecond, float* owed, float dt);

void opx_particles_update(OPXParticles* particles, float dt);

// ── Styles in files ───────────────────────────────────────────────────────────
// assets/particles/sparks.json, read again when you save it, so you can look at the sparks while you
// change them. The names are those of the struct; a range is a number or [min, max], angles are in
// degrees, colours "#RRGGBB" or "#RRGGBBAA", "art" a picture and "then" another style file:
//
//   { "life": [0.2, 0.5], "speed": [40, 120], "spread": 360, "rise": [2, 8], "gravity": 24,
//     "lands": true, "bounce": 0.4, "from": "#FFF0A0", "to": "#FF5A1400", "glow": true }
//
//   const OPXParticleStyle* sparks = opx_assets_particles(engine, "sparks.json");
//
// Never NULL: without the file it says so, and you get plain white dots.
struct OpxiumEngine;
const OPXParticleStyle* opx_assets_particles(struct OpxiumEngine* engine, const char* name);
// The same from text. `engine` is for "art" and "then"; NULL leaves them out. False if it is not JSON;
// names it does not know are said and passed over.
bool opx_particle_style_parse(OPXParticleStyle* out, const char* json, struct OpxiumEngine* engine);

// Queues them all as sprites; those out of view are not queued.
void opx_particles_draw(const OPXParticles* particles, OPXSpriteRenderer* renderer, const OPXCamera* camera);

#endif // OPXIUM_PARTICLES_H
