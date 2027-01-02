#ifndef OPXIUM_STROKES_H
#define OPXIUM_STROKES_H

#include "engine.h"

// Lines with a look: paths, the trail of a sword, lightning, and the images a fast thing leaves
// behind. Places are in the world, widths in world units. Call the drawing from your draw function.

// All zeros is a white line one unit wide over everything. Colours are 0xRRGGBB.
typedef struct {
    float    width;              // 0 is 1
    float    taper;              // how much of the width is gone at the far end: 0 none, 1 a point
    uint32_t color;              // 0 is white; for black use 0x000001
    uint32_t colorEnd;           // turns into this towards the far end; 0 is the same as `color`
    float    clear;              // how see-through, 0 to 1
    float    fade;               // how much of it is gone at the far end, 0 to 1
    OPXBlend blend;
    bool     ground;             // on the ground, under characters: a spell circle
    bool     closed;             // opx_draw_path: back to the first point
    const OPXArt* art;           // a picture along it instead of a plain colour: a rope, a chain
    int      artFrame;
    float    artLength;          // world units each picture covers; 0 stretches one over all of it
} OPXStroke;

// Through the points, in order. Straight pieces that overlap a little where they meet: with a
// see-through thick line the corners show, so bend it with many points.
void opx_draw_path(OpxiumEngine* engine, const Vec3* points, int count, const OPXStroke* style);
// A ring round a place on the ground, or a part of one: from `start` for `sweep` radians
void opx_draw_arc(OpxiumEngine* engine, Vec3 center, float radius, float start, float sweep, const OPXStroke* style);

// ── Trails ────────────────────────────────────────────────────────────────────
//   OPXTrail trail = {.seconds = 0.25f};
//   if (swinging) opx_trail_add(&trail, tip);       // every frame it moves
//   opx_trail_update(&trail, dt);                   // always, so it goes away
//   opx_trail_draw(engine, &trail, &(OPXStroke){.width = 6, .taper = 1, .fade = 1, .color = 0xA0E0FF});
// The newest point is the near end, so taper and fade are towards the past.

#define OPX_TRAIL_POINTS 64

typedef struct {
    float seconds;      // how long each point stays; 0 is 0.3
    float spacing;      // a point nearer than this to the last only moves that; 0 is 1 world unit
    Vec3  points[OPX_TRAIL_POINTS];   // the newest first
    float ages[OPX_TRAIL_POINTS];
    int   count;
} OPXTrail;

void opx_trail_add(OPXTrail* trail, Vec3 at);
void opx_trail_break(OPXTrail* trail);    // forgets it all: after a jump to another place
void opx_trail_update(OPXTrail* trail, float dt);
void opx_trail_draw(OpxiumEngine* engine, const OPXTrail* trail, const OPXStroke* style);

// ── Lightning ─────────────────────────────────────────────────────────────────

typedef struct {
    float    width;        // of the core, in world units; 0 is 1.5
    float    edge;         // the light round it is this many times as wide; 0 is 4, 1 is none
    uint32_t color;        // of the core; 0 is white
    uint32_t edgeColor;    // 0 is a light blue
    float    jitter;       // how far it strays, as a part of its length; 0 is 0.15
    int      branches;     // that leave it
    float    jumps;        // how often a second it takes another shape; 0 is 15, negative never
    OPXBlend blend;        // of the edge. OPX_BLEND_ALPHA is taken as ADD; SUBTRACT is black lightning
} OPXBolt;

// The same seed has the same shapes, and two bolts with different seeds never move alike. NULL for
// the usual look.
void opx_draw_bolt(OpxiumEngine* engine, Vec3 from, Vec3 to, const OPXBolt* style, uint32_t seed);

// Only the shape, in whatever units the ends are in: `count` points (at least 2) from one to the other
void opx_bolt_points(Vec2 from, Vec2 to, float jitter, uint32_t seed, Vec2* out, int count);

// ── After-images ──────────────────────────────────────────────────────────────
//   OPXGhosts ghosts = {.every = 0.04f, .seconds = 0.3f, .color = 0x66AAFF};
//   opx_ghosts_update(&ghosts, dashing, &player, feet, facingLeft, dt);
//   opx_ghosts_draw(engine, &ghosts);          // before the character itself

#define OPX_GHOSTS 16

typedef struct {
    float    every;        // seconds between two; 0 is 0.05
    float    seconds;      // how long each stays; 0 is 0.3
    float    clear;        // how see-through a new one is, 0 to 1
    uint32_t color;        // tint; 0 is none
    OPXBlend blend;
    float    wait;
    int      count;
    struct { const OPXArt* art; int frame; Vec3 feet; bool flipX; float age; } images[OPX_GHOSTS];   // the oldest first
} OPXGhosts;

void opx_ghosts_update(OPXGhosts* ghosts, bool leaving, const OPXArtPlayer* player, Vec3 feet, bool flipX, float dt);
void opx_ghosts_draw(OpxiumEngine* engine, const OPXGhosts* ghosts);

#endif // OPXIUM_STROKES_H
