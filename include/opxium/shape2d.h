#ifndef OPXIUM_SHAPE2D_H
#define OPXIUM_SHAPE2D_H

#include "math.h"
#include <stdbool.h>

// Simple 2D shapes for things that touch each other rather than the tilemap: coins, enemies,
// bullets, explosions, crates. A shape has no position of its own, so one can be shared by every
// coin; pass where each one is when you test it.
//
//   OPXShape2D hero = opx_shape_box(vec2(5, 8)), coin = opx_shape_circle(6);
//   if (opx_shapes_touch(hero, heroPos, coin, coinPos)) collect();

typedef enum { OPX_SHAPE_BOX, OPX_SHAPE_CIRCLE } OPXShapeKind;

typedef struct {
    OPXShapeKind kind;
    Vec2         halfExtents;  // box
    float        radius;       // circle
} OPXShape2D;

typedef struct {
    Vec2  normal;   // points from b towards a: the way to push a out
    float depth;    // how far they overlap along it
} OPXContact2D;

OPXShape2D opx_shape_box(Vec2 halfExtents);
OPXShape2D opx_shape_circle(float radius);

// Do the shapes overlap? Shapes that only share an edge do not.
bool opx_shapes_touch(OPXShape2D a, Vec2 positionA, OPXShape2D b, Vec2 positionB);

// The same, and also how to separate them: moving a by normal * depth makes them just touch.
// `contact` is only written when they overlap.
bool opx_shapes_contact(OPXShape2D a, Vec2 positionA, OPXShape2D b, Vec2 positionB, OPXContact2D* contact);

bool opx_shape_contains(OPXShape2D shape, Vec2 position, Vec2 point);

// Does the line from `from` to `to` hit the shape? *t is how far along, 0 to 1 (may be NULL).
// Starting inside counts as a hit at 0. Use it for bullets, after checking the tilemap with
// opx_tilemap_raycast.
bool opx_shape_raycast(OPXShape2D shape, Vec2 position, Vec2 from, Vec2 to, float* t);

#endif // OPXIUM_SHAPE2D_H
