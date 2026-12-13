#include "physics_internal.h"
#include <float.h>

// ── The simple tests everybody can use ────────────────────────────────────────

bool opx_aabb_vs_aabb(Vec3 posA, Vec3 halfA, Vec3 posB, Vec3 halfB, OPXContact* out) {
    Vec3 d = vec3_sub(posB, posA);
    int axis = 0;
    float least = FLT_MAX;
    for (int k = 0; k < 3; k++) {
        float overlap = halfA.v[k] + halfB.v[k] - fabsf(d.v[k]);
        if (overlap <= 0.0f) return false;
        if (overlap < least) {   // push out where the way is shortest
            least = overlap;
            axis = k;
        }
    }
    if (out) {
        out->depth  = least;
        out->normal = vec3_zero();
        out->normal.v[axis] = d.v[axis] < 0.0f ? -1.0f : 1.0f;
        // The middle of the side of A that was hit, moved along it to be between the two
        for (int k = 0; k < 3; k++) {
            float lo = fmaxf(posA.v[k] - halfA.v[k], posB.v[k] - halfB.v[k]);
            float hi = fminf(posA.v[k] + halfA.v[k], posB.v[k] + halfB.v[k]);
            out->contactPoint.v[k] = (lo + hi) * 0.5f;
        }
    }
    return true;
}

bool opx_sphere_vs_sphere(Vec3 posA, float rA, Vec3 posB, float rB, OPXContact* out) {
    Vec3  d    = vec3_sub(posB, posA);
    float dist = vec3_len(d);
    float sum  = rA + rB;
    if (dist >= sum) return false;

    if (out) {
        out->depth        = sum - dist;
        out->normal       = dist > 1e-7f ? vec3_scale(d, 1.0f / dist) : vec3(0,1,0);
        out->contactPoint = vec3_add(posA, vec3_scale(out->normal, rA - out->depth * 0.5f));
    }
    return true;
}

bool opx_aabb_vs_sphere(Vec3 aabbPos, Vec3 half, Vec3 sphPos, float r, OPXContact* out) {
    Vec3 local = vec3_sub(sphPos, aabbPos), closest;
    for (int k = 0; k < 3; k++) closest.v[k] = fmaxf(-half.v[k], fminf(half.v[k], local.v[k]));
    Vec3  d    = vec3_sub(local, closest);
    float dist = vec3_len(d);
    if (dist >= r) return false;

    if (out) {
        if (dist > 1e-7f) {
            out->normal = vec3_scale(d, 1.0f / dist);
            out->depth  = r - dist;
        } else {   // the centre is inside the box: leave through the nearest side
            int axis = 0;
            for (int k = 1; k < 3; k++)
                if (half.v[k] - fabsf(local.v[k]) < half.v[axis] - fabsf(local.v[axis])) axis = k;
            float side = local.v[axis] < 0.0f ? -1.0f : 1.0f;
            out->normal = vec3_zero();
            out->normal.v[axis] = side;
            out->depth = r + half.v[axis] - fabsf(local.v[axis]);
            closest.v[axis] = side * half.v[axis];
        }
        out->contactPoint = vec3_add(aabbPos, closest);
    }
    return true;
}

// ── Shapes in the world ───────────────────────────────────────────────────────

OPXWorldShape opx_world_shape(const OPXRigidBody* body, const OPXCollider* collider) {
    OPXWorldShape s = {0};
    bool turns = collider->type != OPX_COLLIDER_AABB;
    s.centre = vec3_add(body->position, turns ? quat_rotate(body->rotation, collider->offset) : collider->offset);
    if (collider->type == OPX_COLLIDER_SPHERE) {
        s.kind   = OPX_SHAPE_SPHERE3;
        s.radius = collider->sphere.radius;
        return s;
    }
    for (int k = 0; k < 3; k++) {
        Vec3 axis = vec3_zero();
        axis.v[k] = 1.0f;
        s.axis[k] = turns ? quat_rotate(body->rotation, axis) : axis;
    }
    if (collider->type == OPX_COLLIDER_CAPSULE) {
        s.kind    = OPX_SHAPE_CAPSULE3;
        s.radius  = collider->capsule.radius;
        s.half[1] = collider->capsule.halfLength;
    } else if (collider->type == OPX_COLLIDER_HULL) {
        s.kind = OPX_SHAPE_HULL3;
        s.hull = collider->hull;
    } else {
        s.kind = OPX_SHAPE_BOX3;
        for (int k = 0; k < 3; k++) s.half[k] = collider->aabb.halfExtents.v[k];
    }
    return s;
}

static Vec3 to_local(const OPXWorldShape* shape, Vec3 direction) {
    return vec3(vec3_dot(direction, shape->axis[0]), vec3_dot(direction, shape->axis[1]), vec3_dot(direction, shape->axis[2]));
}

static Vec3 to_world(const OPXWorldShape* shape, Vec3 direction) {
    return vec3_add(vec3_add(vec3_scale(shape->axis[0], direction.x), vec3_scale(shape->axis[1], direction.y)),
                    vec3_scale(shape->axis[2], direction.z));
}

OPXBounds opx_world_shape_bounds(const OPXWorldShape* s) {
    if (s->kind == OPX_SHAPE_HULL3) {
        OPXBounds b = {vec3(INFINITY, INFINITY, INFINITY), vec3(-INFINITY, -INFINITY, -INFINITY)};
        for (int i = 0; i < s->hull->pointCount; i++) {
            Vec3 p = vec3_add(s->centre, to_world(s, s->hull->points[i]));
            for (int k = 0; k < 3; k++) {
                b.min.v[k] = fminf(b.min.v[k], p.v[k]);
                b.max.v[k] = fmaxf(b.max.v[k], p.v[k]);
            }
        }
        return b;
    }
    Vec3 half;
    for (int k = 0; k < 3; k++)
        half.v[k] = s->radius + s->half[0] * fabsf(s->axis[0].v[k]) + s->half[1] * fabsf(s->axis[1].v[k]) +
                    s->half[2] * fabsf(s->axis[2].v[k]);
    return (OPXBounds){vec3_sub(s->centre, half), vec3_add(s->centre, half)};
}

OPXCore opx_world_shape_core(const OPXWorldShape* s) {
    OPXCore core = {{s->centre, s->centre}, s->radius};
    Vec3 reach = vec3_scale(s->axis[1], s->half[1]);   // of a capsule
    if (s->kind == OPX_SHAPE_HULL3) {
        core.end[0] = core.end[1] = vec3_add(s->centre, to_world(s, s->hull->centre));
        core.radius = s->hull->innerRadius;
        return core;
    }
    if (s->kind == OPX_SHAPE_BOX3) {   // as wide as its thinnest side, along its longest
        int longest = 0;
        for (int k = 1; k < 3; k++) if (s->half[k] > s->half[longest]) longest = k;
        core.radius = fminf(s->half[0], fminf(s->half[1], s->half[2]));
        reach = vec3_scale(s->axis[longest], s->half[longest] - core.radius);
    }
    core.end[0] = vec3_sub(s->centre, reach);
    core.end[1] = vec3_add(s->centre, reach);
    return core;
}

static void one_point(OPXManifold* out, Vec3 normal, Vec3 point, float depth) {
    out->normal   = normal;
    out->count    = 1;
    out->point[0] = point;
    out->depth[0] = depth;
}

// ── Box against box ───────────────────────────────────────────────────────────
//
// Two boxes are apart if you can slide a flat sheet between them, and it is enough to try the
// directions of their sides and the directions at right angles to one edge of each: fifteen in
// all (the separating axis theorem). If none works they touch, and the direction in which they
// overlap least is the way to push them apart.

// How far the boxes are apart along `axis` (length 1), negative when they overlap
static float gap_along(const OPXWorldShape* a, const OPXWorldShape* b, Vec3 between, Vec3 axis) {
    float reach = 0.0f;
    for (int k = 0; k < 3; k++)
        reach += a->half[k] * fabsf(vec3_dot(a->axis[k], axis)) + b->half[k] * fabsf(vec3_dot(b->axis[k], axis));
    return fabsf(vec3_dot(between, axis)) - reach;
}

// The middle of the edge of `box` along axis `edge` that lies furthest in `direction`
static Vec3 edge_towards(const OPXWorldShape* box, int edge, Vec3 direction) {
    Vec3 p = box->centre;
    for (int k = 0; k < 3; k++)
        if (k != edge)
            p = vec3_add(p, vec3_scale(box->axis[k], vec3_dot(box->axis[k], direction) < 0.0f ? -box->half[k] : box->half[k]));
    return p;
}

// Keeps the part of a polygon on the inner side of a plane: dot(p, normal) <= limit
static int clip(const Vec3* in, int count, Vec3 normal, float limit, Vec3* out) {
    int kept = 0;
    for (int i = 0; i < count; i++) {
        Vec3 p = in[i], q = in[(i + 1) % count];
        float dp = vec3_dot(p, normal) - limit, dq = vec3_dot(q, normal) - limit;
        if (dp <= 0.0f) out[kept++] = p;
        if ((dp < 0.0f && dq > 0.0f) || (dp > 0.0f && dq < 0.0f)) out[kept++] = vec3_lerp(p, q, dp / (dp - dq));
    }
    return kept;
}

// The side of `ref` facing `normal` against the side of `other` that faces it: the overlap of the
// two rectangles, as points with a depth
static void face_points(const OPXWorldShape* ref, int face, Vec3 normal, const OPXWorldShape* other, OPXManifold* out) {
    int facing = 0;
    float most = -1.0f;
    for (int k = 0; k < 3; k++) {
        float along = fabsf(vec3_dot(other->axis[k], normal));
        if (along > most) { most = along; facing = k; }
    }
    float side = vec3_dot(other->axis[facing], normal) > 0.0f ? -1.0f : 1.0f;
    Vec3 middle = vec3_add(other->centre, vec3_scale(other->axis[facing], side * other->half[facing]));
    Vec3 u = vec3_scale(other->axis[(facing + 1) % 3], other->half[(facing + 1) % 3]);
    Vec3 v = vec3_scale(other->axis[(facing + 2) % 3], other->half[(facing + 2) % 3]);
    // A rectangle cut by four planes has at most eight corners
    Vec3 polygon[OPX_MANIFOLD_MAX + 4] = {
        vec3_add(vec3_add(middle, u), v), vec3_add(vec3_sub(middle, u), v),
        vec3_sub(vec3_sub(middle, u), v), vec3_sub(vec3_add(middle, u), v),
    };
    Vec3 cut[OPX_MANIFOLD_MAX + 4];
    int count = 4;
    for (int i = 1; i < 3; i++) {
        Vec3 axis = ref->axis[(face + i) % 3];
        float centre = vec3_dot(ref->centre, axis), half = ref->half[(face + i) % 3];
        count = clip(polygon, count, axis, centre + half, cut);
        count = clip(cut, count, vec3_neg(axis), half - centre, polygon);
    }
    float surface = vec3_dot(ref->centre, normal) + ref->half[face];
    for (int i = 0; i < count && out->count < OPX_MANIFOLD_MAX; i++) {
        float depth = surface - vec3_dot(polygon[i], normal);
        if (depth < 0.0f) continue;
        out->point[out->count] = vec3_add(polygon[i], vec3_scale(normal, depth * 0.5f));
        out->depth[out->count++] = depth;
    }
}

// Half way between two lines where they are closest: p along u and q along v, both of length 1
static Vec3 between_lines(Vec3 p, Vec3 u, Vec3 q, Vec3 v) {
    Vec3 w = vec3_sub(p, q);
    float uv = vec3_dot(u, v), uw = vec3_dot(u, w), vw = vec3_dot(v, w), d = 1.0f - uv * uv;
    p = vec3_add(p, vec3_scale(u, (uv * vw - uw) / d));
    q = vec3_add(q, vec3_scale(v, (vw - uv * uw) / d));
    return vec3_scale(vec3_add(p, q), 0.5f);
}

static bool box_vs_box(const OPXWorldShape* a, const OPXWorldShape* b, OPXManifold* out) {
    Vec3 between = vec3_sub(b->centre, a->centre), normal = vec3_zero();
    float best = -FLT_MAX;
    int kind = 0;   // 0-2 a side of A, 3-5 a side of B, 6-14 two edges
    for (int k = 0; k < 6; k++) {
        Vec3 axis = k < 3 ? a->axis[k] : b->axis[k - 3];
        float gap = gap_along(a, b, between, axis);
        if (gap >= 0.0f) return false;
        // A tiny preference for the first one found, so that the choice does not flicker
        if (gap > best + 1e-4f) { best = gap; normal = axis; kind = k; }
    }
    float bestFace = best;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            Vec3 axis = vec3_cross(a->axis[i], b->axis[j]);
            float length = vec3_len(axis);
            if (length < 1e-3f) continue;   // the edges are parallel: the sides have covered this
            axis = vec3_scale(axis, 1.0f / length);
            float gap = gap_along(a, b, between, axis);
            if (gap >= 0.0f) return false;
            // Sides give steadier contacts, so an edge has to be clearly better
            if (gap > best && gap > bestFace * 0.9f + 1e-3f) { best = gap; normal = axis; kind = 6 + i * 3 + j; }
        }
    }
    if (vec3_dot(normal, between) < 0.0f) normal = vec3_neg(normal);
    out->normal = normal;
    out->count  = 0;

    if (kind >= 6) {   // where the two edges pass each other
        int i = (kind - 6) / 3, j = (kind - 6) % 3;
        Vec3 p = edge_towards(a, i, normal), q = edge_towards(b, j, vec3_neg(normal));
        one_point(out, normal, between_lines(p, a->axis[i], q, b->axis[j]), -best);
    } else if (kind < 3) {
        face_points(a, kind, normal, b, out);
    } else {
        face_points(b, kind - 3, vec3_neg(normal), a, out);
    }
    return out->count > 0;
}

static bool box_vs_sphere(const OPXWorldShape* box, const OPXWorldShape* sphere, OPXManifold* out) {
    // The box sits still at the origin when seen from the box
    OPXContact c;
    if (!opx_aabb_vs_sphere(vec3_zero(), vec3(box->half[0], box->half[1], box->half[2]),
                            to_local(box, vec3_sub(sphere->centre, box->centre)), sphere->radius, &c)) return false;
    one_point(out, to_world(box, c.normal), vec3_add(box->centre, to_world(box, c.contactPoint)), c.depth);
    return true;
}

// ── Solids in the world ───────────────────────────────────────────────────────

// A hull or a box, with its corners and sides where they are in the world
typedef struct {
    const OPXHull* hull;                   // which corners belong to which side
    Vec3  centre;
    Vec3  point[OPX_HULL_MAX_POINTS];
    Vec3  normal[OPX_HULL_MAX_FACES];
    float limit[OPX_HULL_MAX_FACES];
} Solid;

static void make_solid(const OPXWorldShape* s, Solid* out) {
    bool box = s->kind == OPX_SHAPE_BOX3;
    const OPXHull* h = out->hull = box ? &opx_box_hull : s->hull;
    Vec3 size = box ? vec3(s->half[0], s->half[1], s->half[2]) : vec3(1, 1, 1);
    out->centre = vec3_add(s->centre, to_world(s, h->centre));
    for (int i = 0; i < h->pointCount; i++)
        out->point[i] = vec3_add(s->centre, to_world(s, opx_multiply(h->points[i], size)));
    for (int f = 0; f < h->faceCount; f++) {
        out->normal[f] = to_world(s, h->normals[f]);
        out->limit[f]  = vec3_dot(out->normal[f], s->centre) + (box ? s->half[f / 2] : h->limits[f]);
    }
}

// How far a point is outside the walls that stand on the edges of a side, the furthest one
static float beside_face(const Solid* s, int face, Vec3 p) {
    const uint8_t* c = &s->hull->corners[s->hull->firstCorner[face]];
    int corners = s->hull->firstCorner[face + 1] - s->hull->firstCorner[face];
    float most = -INFINITY;
    for (int i = 0; i < corners; i++) {
        Vec3 from = s->point[c[i]], along = vec3_sub(s->point[c[(i + 1) % corners]], from);
        most = fmaxf(most, vec3_dot(vec3_norm(vec3_cross(along, s->normal[face])), vec3_sub(p, from)));
    }
    return most;
}

// ── Solid against solid ───────────────────────────────────────────────────────
//
// The same idea as for two boxes, with more sides. For two edges there is a shortcut: the sheet
// between them only separates the solids if the edges really cross when you slide one solid along
// the other, and that can be read from the directions of the four sides next to them.

static bool edges_cross(const Solid* a, const OPXHullEdge* e, Vec3 alongA, const Solid* b, const OPXHullEdge* f, Vec3 alongB) {
    float leftB = vec3_dot(b->normal[f->left], alongA), rightB = vec3_dot(b->normal[f->right], alongA);
    float leftA = vec3_dot(a->normal[e->left], alongB), rightA = vec3_dot(a->normal[e->right], alongB);
    return leftB * rightB < 0.0f && leftA * rightA < 0.0f && leftB * rightA < 0.0f;
}

// How far `b` is past `a` in this direction, looking at every corner
static float gap_between(const Solid* a, const Solid* b, Vec3 axis) {
    float end = -INFINITY, start = INFINITY;
    for (int i = 0; i < a->hull->pointCount; i++) end = fmaxf(end, vec3_dot(axis, a->point[i]));
    for (int i = 0; i < b->hull->pointCount; i++) start = fminf(start, vec3_dot(axis, b->point[i]));
    return start - end;
}

// The side of `a` that `b` is furthest outside of, and how far (negative: it sticks in)
static float widest_gap(const Solid* a, const Solid* b, int* face) {
    float best = -INFINITY;
    for (int f = 0; f < a->hull->faceCount; f++) {
        float gap = INFINITY;
        for (int i = 0; i < b->hull->pointCount; i++) gap = fminf(gap, vec3_dot(a->normal[f], b->point[i]));
        gap -= a->limit[f];
        if (gap > best) { best = gap; *face = f; }
        if (gap >= 0.0f) break;
    }
    return best;
}

// Side `face` of `ref` against the side of `other` that sticks into it, cut off where it hangs
// over the edges. That is the side that faces it most, of those at the deepest corner: a sharp
// point can have its flattest side far away from its tip.
static void side_points(const Solid* ref, int face, const Solid* other, OPXManifold* out) {
    Vec3 normal = ref->normal[face];
    int facing = 0, tip = 0;
    float least = INFINITY, low = INFINITY;
    for (int i = 0; i < other->hull->pointCount; i++) {
        float height = vec3_dot(other->point[i], normal);
        if (height < low) { low = height; tip = i; }
    }
    for (int f = 0; f < other->hull->faceCount; f++) {
        bool atTip = false;
        for (int c = other->hull->firstCorner[f]; c < other->hull->firstCorner[f + 1]; c++) atTip |= other->hull->corners[c] == tip;
        float along = vec3_dot(other->normal[f], normal);
        if (atTip && along < least) { least = along; facing = f; }
    }
    // Every cut adds at most one corner
    Vec3 buffer[2][2 * OPX_HULL_MAX_POINTS], *polygon = buffer[0], *cut = buffer[1];
    int count = 0;
    for (int c = other->hull->firstCorner[facing]; c < other->hull->firstCorner[facing + 1]; c++)
        polygon[count++] = other->point[other->hull->corners[c]];
    const uint8_t* c = &ref->hull->corners[ref->hull->firstCorner[face]];
    int corners = ref->hull->firstCorner[face + 1] - ref->hull->firstCorner[face];
    for (int i = 0; i < corners && count > 0; i++) {
        Vec3 from = ref->point[c[i]], outward = vec3_norm(vec3_cross(vec3_sub(ref->point[c[(i + 1) % corners]], from), normal));
        count = clip(polygon, count, outward, vec3_dot(outward, from), cut);
        Vec3* swap = polygon; polygon = cut; cut = swap;
    }

    float depth[2 * OPX_HULL_MAX_POINTS];
    int under = 0, deepest = 0;
    for (int i = 0; i < count; i++) {
        float d = ref->limit[face] - vec3_dot(polygon[i], normal);
        if (d < 0.0f) continue;
        polygon[under] = polygon[i];
        depth[under]   = d;
        if (d > depth[deepest]) deepest = under;
        under++;
    }
    // Too many to keep? Then the deepest and an even choice of the others, going round from there
    out->count = under < OPX_MANIFOLD_MAX ? under : OPX_MANIFOLD_MAX;
    for (int i = 0; i < out->count; i++) {
        int k = (deepest + i * under / out->count) % under;
        out->point[i] = vec3_add(polygon[k], vec3_scale(normal, depth[k] * 0.5f));
        out->depth[i] = depth[k];
    }
    if (under > 0) return;
    // The tip is beside this side of `ref`, so nothing of the other one is left. They do overlap.
    one_point(out, normal, vec3_add(other->point[tip], vec3_scale(normal, (ref->limit[face] - low) * 0.5f)), ref->limit[face] - low);
}

static bool solid_vs_solid(const Solid* a, const Solid* b, OPXManifold* out) {
    int faceA = 0, faceB = 0;
    float gapA = widest_gap(a, b, &faceA);
    if (gapA >= 0.0f) return false;
    float gapB = widest_gap(b, a, &faceB);
    if (gapB >= 0.0f) return false;
    // A tiny preference for A, so that the choice does not flicker
    float bestFace = gapB > gapA + 1e-4f ? gapB : gapA, best = bestFace;

    int edgeA = -1, edgeB = -1;
    Vec3 normal = vec3_zero();
    for (int i = 0; i < a->hull->edgeCount; i++) {
        const OPXHullEdge* e = &a->hull->edges[i];
        Vec3 p = a->point[e->from], u = vec3_sub(a->point[e->to], p);
        for (int j = 0; j < b->hull->edgeCount; j++) {
            const OPXHullEdge* f = &b->hull->edges[j];
            Vec3 q = b->point[f->from], v = vec3_sub(b->point[f->to], q);
            if (!edges_cross(a, e, u, b, f, v)) continue;
            Vec3 axis = vec3_cross(u, v);
            float length = vec3_len(axis);
            if (length < 1e-3f * sqrtf(vec3_dot(u, u) * vec3_dot(v, v))) continue;   // parallel: the sides have covered this
            axis = vec3_scale(axis, (vec3_dot(axis, vec3_sub(p, a->centre)) < 0.0f ? -1.0f : 1.0f) / length);
            float gap = vec3_dot(axis, vec3_sub(q, p));
            // Sides give steadier contacts, so an edge has to be clearly better
            if (gap <= best || gap <= bestFace * 0.9f + 1e-3f) continue;
            // Next to nearly flat edges the shortcut can be fooled by rounding, so before this one
            // decides anything it is measured properly. That is seldom needed.
            gap = gap_between(a, b, axis);
            if (gap >= 0.0f) return false;
            if (gap > best && gap > bestFace * 0.9f + 1e-3f) { best = gap; normal = axis; edgeA = i; edgeB = j; }
        }
    }
    out->count = 0;
    if (edgeA >= 0) {
        const OPXHullEdge *e = &a->hull->edges[edgeA], *f = &b->hull->edges[edgeB];
        Vec3 p = a->point[e->from], q = b->point[f->from];
        one_point(out, normal, between_lines(p, vec3_norm(vec3_sub(a->point[e->to], p)),
                                             q, vec3_norm(vec3_sub(b->point[f->to], q))), -best);
    } else if (gapB > gapA + 1e-4f) {
        side_points(b, faceB, a, out);
        out->normal = vec3_neg(b->normal[faceB]);
    } else {
        side_points(a, faceA, b, out);
        out->normal = a->normal[faceA];
    }
    return out->count > 0;
}

// ── Round shapes ──────────────────────────────────────────────────────────────
//
// A ball is a point and a capsule is a line, both with a thick skin. So the question is how close
// that point or line comes to the other shape.

static float clamp01(float t) { return fmaxf(0.0f, fminf(1.0f, t)); }

// The points of two line pieces that are closest to each other. Either may be a single point.
static void closest_points(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Vec3* onAB, Vec3* onCD) {
    Vec3 u = vec3_sub(b, a), v = vec3_sub(d, c), w = vec3_sub(a, c);
    float uu = vec3_dot(u, u), vv = vec3_dot(v, v), uv = vec3_dot(u, v), uw = vec3_dot(u, w), vw = vec3_dot(v, w);
    float s = 0.0f, t = 0.0f;
    if (uu > 0.0f) {
        float apart = uu * vv - uv * uv;
        s = apart > 1e-6f * uu * vv ? clamp01((uv * vw - uw * vv) / apart) : 0.0f;   // parallel: any will do
    }
    if (vv > 0.0f) t = (uv * s + vw) / vv;
    if (t < 0.0f || t > 1.0f || vv <= 0.0f) {   // beyond an end: then that end, and what is closest to it
        t = clamp01(t);
        if (uu > 0.0f) s = clamp01((uv * t - uw) / uu);
    }
    *onAB = vec3_add(a, vec3_scale(u, s));
    *onCD = vec3_add(c, vec3_scale(v, t));
}

static void capsule_ends(const OPXWorldShape* s, Vec3 ends[2]) {
    Vec3 reach = vec3_scale(s->axis[1], s->half[1]);
    ends[0] = vec3_sub(s->centre, reach);
    ends[1] = vec3_add(s->centre, reach);
}

static bool add_point(OPXManifold* out, Vec3 a, float radiusA, Vec3 b, float radiusB) {
    OPXContact c;
    if (!opx_sphere_vs_sphere(a, radiusA, b, radiusB, &c)) return false;
    if (out->count == 0) out->normal = c.normal;
    out->point[out->count]   = c.contactPoint;
    out->depth[out->count++] = c.depth;
    return true;
}

static bool round_vs_round(const OPXWorldShape* a, const OPXWorldShape* b, OPXManifold* out) {
    Vec3 p[2], q[2], u, v;
    capsule_ends(a, p);
    capsule_ends(b, q);
    out->count = 0;
    u = vec3_sub(p[1], p[0]);
    v = vec3_sub(q[1], q[0]);
    float uu = vec3_dot(u, u), vv = vec3_dot(v, v), uv = vec3_dot(u, v);
    if (uu > 0.0f && vv > 0.0f && uv * uv > 0.999f * uu * vv) {
        // Side by side, like logs: one point at each end of the part where they are next to each other
        float s0 = clamp01(vec3_dot(vec3_sub(q[0], p[0]), u) / uu), s1 = clamp01(vec3_dot(vec3_sub(q[1], p[0]), u) / uu);
        if (fabsf(s0 - s1) > 1e-3f) {
            for (int i = 0; i < 2; i++) {
                Vec3 onA = vec3_add(p[0], vec3_scale(u, i == 0 ? s0 : s1)), onB = vec3_zero();
                closest_points(onA, onA, q[0], q[1], &onA, &onB);
                add_point(out, onA, a->radius, onB, b->radius);
            }
            return out->count > 0;
        }
    }
    Vec3 onA, onB;
    closest_points(p[0], p[1], q[0], q[1], &onA, &onB);
    return add_point(out, onA, a->radius, onB, b->radius);
}

// The normal points from the solid to the round shape
static bool solid_vs_round(const Solid* s, const OPXWorldShape* round, OPXManifold* out) {
    Vec3 ends[2];
    capsule_ends(round, ends);
    float highest = -INFINITY, enter = 0.0f, leave = 1.0f;   // the part of the line inside the solid
    int top = 0;
    for (int f = 0; f < s->hull->faceCount; f++) {
        float d0 = vec3_dot(s->normal[f], ends[0]) - s->limit[f], d1 = vec3_dot(s->normal[f], ends[1]) - s->limit[f];
        float low = fminf(d0, d1);
        if (low >= round->radius) return false;
        if (low > highest) { highest = low; top = f; }
        if (d0 > 0.0f && d1 > 0.0f) leave = -1.0f;
        else if (d0 > 0.0f) enter = fmaxf(enter, d0 / (d0 - d1));
        else if (d1 > 0.0f) leave = fminf(leave, d0 / (d0 - d1));
    }

    Vec3 normal = s->normal[top], onSolid = vec3_zero(), onLine = vec3_zero();
    float distance = highest;
    if (enter > leave) {   // outside: the closest is above a side, or else at an edge
        distance = INFINITY;
        for (int f = 0; f < s->hull->faceCount; f++) {
            for (int i = 0; i < 2; i++) {
                float d = vec3_dot(s->normal[f], ends[i]) - s->limit[f];
                if (d < 0.0f || d >= distance || beside_face(s, f, ends[i]) > 0.0f) continue;
                distance = d;
                onLine   = ends[i];
                onSolid  = vec3_sub(ends[i], vec3_scale(s->normal[f], d));
            }
        }
        for (int e = 0; e < s->hull->edgeCount; e++) {
            Vec3 p, q;
            closest_points(s->point[s->hull->edges[e].from], s->point[s->hull->edges[e].to], ends[0], ends[1], &p, &q);
            float d = vec3_len(vec3_sub(q, p));
            if (d >= distance) continue;
            distance = d;
            onLine   = q;
            onSolid  = p;
        }
        if (distance >= round->radius) return false;
        if (distance > 1e-6f) normal = vec3_scale(vec3_sub(onLine, onSolid), 1.0f / distance);
    } else {
        onLine  = vec3_lerp(ends[0], ends[1], (enter + leave) * 0.5f);
        onSolid = onLine;
    }

    // A capsule that lies flat on a side touches it all along, so one point would let it wobble
    int flat = 0;
    for (int f = 1; f < s->hull->faceCount; f++)
        if (vec3_dot(s->normal[f], normal) > vec3_dot(s->normal[flat], normal)) flat = f;
    if (vec3_dot(s->normal[flat], normal) > 0.99f && round->half[1] > 0.0f) {
        const uint8_t* c = &s->hull->corners[s->hull->firstCorner[flat]];
        int corners = s->hull->firstCorner[flat + 1] - s->hull->firstCorner[flat];
        float from = 0.0f, to = 1.0f;
        for (int i = 0; i < corners; i++) {
            Vec3 corner = s->point[c[i]], wall = vec3_cross(vec3_sub(s->point[c[(i + 1) % corners]], corner), s->normal[flat]);
            float d0 = vec3_dot(wall, vec3_sub(ends[0], corner)), d1 = vec3_dot(wall, vec3_sub(ends[1], corner));
            if (d0 > 0.0f && d1 > 0.0f) to = -1.0f;
            else if (d0 > 0.0f) from = fmaxf(from, d0 / (d0 - d1));
            else if (d1 > 0.0f) to = fminf(to, d0 / (d0 - d1));
        }
        out->normal = s->normal[flat];
        out->count  = 0;
        for (int i = 0; i < 2 && from <= to; i++) {
            Vec3 p = vec3_lerp(ends[0], ends[1], i == 0 ? from : to);
            float above = vec3_dot(s->normal[flat], p) - s->limit[flat];
            if (above >= round->radius) continue;
            out->point[out->count]   = vec3_sub(p, vec3_scale(s->normal[flat], (above + round->radius) * 0.5f));
            out->depth[out->count++] = round->radius - above;
        }
        // Unless the deepest place is past the edge of the side: then that one is the better choice
        if (out->count == 2 && fmaxf(out->depth[0], out->depth[1]) > round->radius * 0.97f - distance) return true;
    }
    one_point(out, normal, vec3_scale(vec3_add(onSolid, vec3_sub(onLine, vec3_scale(normal, round->radius))), 0.5f),
              round->radius - distance);
    return true;
}

// ── Any two shapes ────────────────────────────────────────────────────────────

bool opx_world_shapes_touch(const OPXWorldShape* a, const OPXWorldShape* b, OPXManifold* out) {
    bool roundA = a->kind <= OPX_SHAPE_CAPSULE3, roundB = b->kind <= OPX_SHAPE_CAPSULE3;
    if (roundA && roundB) return round_vs_round(a, b, out);
    if (a->kind == OPX_SHAPE_BOX3 && b->kind == OPX_SHAPE_BOX3) return box_vs_box(a, b, out);
    if (roundA) {
        if (!opx_world_shapes_touch(b, a, out)) return false;
        out->normal = vec3_neg(out->normal);   // from A to B
        return true;
    }
    if (a->kind == OPX_SHAPE_BOX3 && b->kind == OPX_SHAPE_SPHERE3) return box_vs_sphere(a, b, out);
    Solid solidA, solidB;
    make_solid(a, &solidA);
    if (roundB) return solid_vs_round(&solidA, b, out);
    make_solid(b, &solidB);
    return solid_vs_solid(&solidA, &solidB, out);
}

// ── Rays ──────────────────────────────────────────────────────────────────────

// A hit only counts when it comes before `t`, which it then replaces
static bool ray_vs_ball(Vec3 centre, float radius, Vec3 from, Vec3 way, float* t, Vec3* normal) {
    Vec3 start = vec3_sub(from, centre);
    float a = vec3_dot(way, way), b = vec3_dot(start, way), c = vec3_dot(start, start) - radius * radius;
    if (c <= 0.0f) { *t = 0.0f; *normal = vec3_neg(vec3_norm(way)); return true; }
    float root = b * b - a * c;
    if (a <= 0.0f || b >= 0.0f || root < 0.0f) return false;
    float hit = (-b - sqrtf(root)) / a;
    if (hit > *t) return false;
    *t = hit;
    *normal = vec3_norm(vec3_add(start, vec3_scale(way, hit)));
    return true;
}

static bool ray_vs_capsule(Vec3 p, Vec3 q, float radius, Vec3 from, Vec3 way, float* t, Vec3* normal) {
    bool any = ray_vs_ball(p, radius, from, way, t, normal);
    any |= ray_vs_ball(q, radius, from, way, t, normal);
    Vec3 line = vec3_sub(q, p), start = vec3_sub(from, p);
    float length = vec3_dot(line, line);
    if (length <= 0.0f) return any;
    // Seen from the end of the line it is a circle
    float at = vec3_dot(start, line) / length, per = vec3_dot(way, line) / length;
    Vec3 s = vec3_sub(start, vec3_scale(line, at)), w = vec3_sub(way, vec3_scale(line, per));
    float a = vec3_dot(w, w), b = vec3_dot(s, w), c = vec3_dot(s, s) - radius * radius, root = b * b - a * c;
    if (c <= 0.0f && at >= 0.0f && at <= 1.0f) { *t = 0.0f; *normal = vec3_neg(vec3_norm(way)); return true; }
    if (c <= 0.0f || a <= 0.0f || b >= 0.0f || root < 0.0f) return any;
    float hit = (-b - sqrtf(root)) / a, where = at + per * hit;
    if (hit > *t || where < 0.0f || where > 1.0f) return any;
    *t = hit;
    *normal = vec3_norm(vec3_add(s, vec3_scale(w, hit)));
    return true;
}

// A ball against a solid is a point against a solid with a thick skin: every side moves outward,
// and every edge becomes a capsule
static bool ray_vs_solid(const Solid* s, float radius, Vec3 from, Vec3 way, float* t, Vec3* normal) {
    float enter = 0.0f, leave = 1.0f;
    int side = -1;
    bool outside = false;
    for (int f = 0; f < s->hull->faceCount; f++) {
        float height = vec3_dot(s->normal[f], from) - s->limit[f], rise = vec3_dot(s->normal[f], way);
        outside |= height > 0.0f;
        if (radius > 0.0f) {
            if (height > 0.0f && height <= radius && beside_face(s, f, from) <= 0.0f) { *t = 0.0f; *normal = s->normal[f]; return true; }
            float hit = rise < 0.0f ? (radius - height) / rise : -1.0f;
            if (hit < 0.0f || hit > *t || beside_face(s, f, vec3_add(from, vec3_scale(way, hit))) > 0.0f) continue;
            *t = hit;
            *normal = s->normal[f];
            side = f;
        } else if (rise == 0.0f) {
            if (height > 0.0f) return false;
        } else if (rise < 0.0f) {
            if (-height / rise > enter) { enter = -height / rise; side = f; }
        } else {
            leave = fminf(leave, -height / rise);
        }
    }
    if (!outside) { *t = 0.0f; *normal = vec3_neg(vec3_norm(way)); return true; }
    if (radius <= 0.0f) {
        if (enter > leave || side < 0) return false;
        *t = enter;
        *normal = s->normal[side];
        return true;
    }
    bool any = side >= 0;
    for (int e = 0; e < s->hull->edgeCount; e++)
        any |= ray_vs_capsule(s->point[s->hull->edges[e].from], s->point[s->hull->edges[e].to], radius, from, way, t, normal);
    return any;
}

bool opx_world_shape_ray(const OPXWorldShape* s, Vec3 from, Vec3 way, float radius, float* t, Vec3* normal) {
    *t = 1.0f;
    if (s->kind == OPX_SHAPE_SPHERE3) return ray_vs_ball(s->centre, s->radius + radius, from, way, t, normal);
    if (s->kind == OPX_SHAPE_CAPSULE3) {
        Vec3 ends[2];
        capsule_ends(s, ends);
        return ray_vs_capsule(ends[0], ends[1], s->radius + radius, from, way, t, normal);
    }
    Solid solid;
    make_solid(s, &solid);
    return ray_vs_solid(&solid, radius, from, way, t, normal);
}
