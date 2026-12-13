#include "opxium/shape2d.h"
#include <math.h>

OPXShape2D opx_shape_box(Vec2 halfExtents) {
    return (OPXShape2D){.kind = OPX_SHAPE_BOX, .halfExtents = halfExtents, .radius = 0.0f};
}

OPXShape2D opx_shape_circle(float radius) {
    return (OPXShape2D){.kind = OPX_SHAPE_CIRCLE, .halfExtents = vec2(radius, radius), .radius = radius};
}

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Each test gives the way to push a out of b, where d is a's position as seen from b

static bool box_box(Vec2 halfA, Vec2 halfB, Vec2 d, OPXContact2D* c) {
    float overlapX = halfA.x + halfB.x - fabsf(d.x);
    float overlapY = halfA.y + halfB.y - fabsf(d.y);
    if (overlapX <= 0.0f || overlapY <= 0.0f) return false;
    if (overlapX < overlapY) *c = (OPXContact2D){vec2(d.x < 0.0f ? -1.0f : 1.0f, 0), overlapX};
    else                     *c = (OPXContact2D){vec2(0, d.y < 0.0f ? -1.0f : 1.0f), overlapY};
    return true;
}

static bool circle_circle(float radiusA, float radiusB, Vec2 d, OPXContact2D* c) {
    float reach = radiusA + radiusB, dist = vec2_len(d);
    if (dist >= reach) return false;
    c->normal = dist > 0.0f ? vec2_scale(d, 1.0f / dist) : vec2(0, -1);   // same spot: any way will do
    c->depth  = reach - dist;
    return true;
}

static bool circle_box(float radius, Vec2 half, Vec2 d, OPXContact2D* c) {
    Vec2 nearest = vec2(clampf(d.x, -half.x, half.x), clampf(d.y, -half.y, half.y));
    if (nearest.x == d.x && nearest.y == d.y)   // the centre is inside: leave by the nearest side
        return box_box(vec2(radius, radius), half, d, c);
    return circle_circle(radius, 0.0f, vec2_sub(d, nearest), c);
}

bool opx_shapes_contact(OPXShape2D a, Vec2 positionA, OPXShape2D b, Vec2 positionB, OPXContact2D* contact) {
    Vec2 d = vec2_sub(positionA, positionB);
    OPXContact2D c;
    bool hit;
    if (a.kind == OPX_SHAPE_BOX && b.kind == OPX_SHAPE_BOX) {
        hit = box_box(a.halfExtents, b.halfExtents, d, &c);
    } else if (a.kind == OPX_SHAPE_CIRCLE && b.kind == OPX_SHAPE_CIRCLE) {
        hit = circle_circle(a.radius, b.radius, d, &c);
    } else if (a.kind == OPX_SHAPE_CIRCLE) {
        hit = circle_box(a.radius, b.halfExtents, d, &c);
    } else {
        hit = circle_box(b.radius, a.halfExtents, vec2_scale(d, -1.0f), &c);
        if (hit) c.normal = vec2_scale(c.normal, -1.0f);
    }
    if (hit && contact) *contact = c;
    return hit;
}

bool opx_shapes_touch(OPXShape2D a, Vec2 positionA, OPXShape2D b, Vec2 positionB) {
    return opx_shapes_contact(a, positionA, b, positionB, NULL);
}

bool opx_shape_contains(OPXShape2D shape, Vec2 position, Vec2 point) {
    Vec2 d = vec2_sub(point, position);
    if (shape.kind == OPX_SHAPE_CIRCLE) return vec2_len(d) <= shape.radius;
    return fabsf(d.x) <= shape.halfExtents.x && fabsf(d.y) <= shape.halfExtents.y;
}

static bool clip(float start, float delta, float half, float* t0, float* t1) {
    if (delta == 0.0f) return fabsf(start) <= half;
    float a = (-half - start) / delta, b = (half - start) / delta;
    *t0 = fmaxf(*t0, fminf(a, b));
    *t1 = fminf(*t1, fmaxf(a, b));
    return *t0 <= *t1;
}

bool opx_shape_raycast(OPXShape2D shape, Vec2 position, Vec2 from, Vec2 to, float* t) {
    Vec2 s = vec2_sub(from, position), d = vec2_sub(to, from);
    float hit = 0.0f;
    if (!opx_shape_contains(shape, position, from)) {
        if (shape.kind == OPX_SHAPE_BOX) {
            float t0 = 0.0f, t1 = 1.0f;
            if (!clip(s.x, d.x, shape.halfExtents.x, &t0, &t1) || !clip(s.y, d.y, shape.halfExtents.y, &t0, &t1))
                return false;
            hit = t0;
        } else {
            // Solve |s + d * t| = radius for the first t
            float a = d.x * d.x + d.y * d.y, b = s.x * d.x + s.y * d.y;
            float c = s.x * s.x + s.y * s.y - shape.radius * shape.radius;
            float root = b * b - a * c;
            if (a <= 0.0f || root < 0.0f) return false;
            hit = (-b - sqrtf(root)) / a;
            if (hit < 0.0f || hit > 1.0f) return false;
        }
    }
    if (t) *t = hit;
    return true;
}
