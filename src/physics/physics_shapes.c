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
        s.sphere = true;
        s.radius = collider->sphere.radius;
        return s;
    }
    for (int k = 0; k < 3; k++) {
        Vec3 axis = vec3_zero();
        axis.v[k] = 1.0f;
        s.axis[k] = turns ? quat_rotate(body->rotation, axis) : axis;
        s.half[k] = collider->aabb.halfExtents.v[k];
    }
    return s;
}

OPXBounds opx_world_shape_bounds(const OPXWorldShape* s) {
    Vec3 half;
    for (int k = 0; k < 3; k++)
        half.v[k] = s->sphere ? s->radius
                              : s->half[0] * fabsf(s->axis[0].v[k]) + s->half[1] * fabsf(s->axis[1].v[k]) +
                                s->half[2] * fabsf(s->axis[2].v[k]);
    return (OPXBounds){vec3_sub(s->centre, half), vec3_add(s->centre, half)};
}

static Vec3 to_local(const OPXWorldShape* box, Vec3 direction) {
    return vec3(vec3_dot(direction, box->axis[0]), vec3_dot(direction, box->axis[1]), vec3_dot(direction, box->axis[2]));
}

static Vec3 to_world(const OPXWorldShape* box, Vec3 direction) {
    return vec3_add(vec3_add(vec3_scale(box->axis[0], direction.x), vec3_scale(box->axis[1], direction.y)),
                    vec3_scale(box->axis[2], direction.z));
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
        Vec3 u = a->axis[i], v = b->axis[j], w = vec3_sub(p, q);
        float uv = vec3_dot(u, v), uw = vec3_dot(u, w), vw = vec3_dot(v, w), d = 1.0f - uv * uv;
        p = vec3_add(p, vec3_scale(u, (uv * vw - uw) / d));
        q = vec3_add(q, vec3_scale(v, (vw - uv * uw) / d));
        one_point(out, normal, vec3_scale(vec3_add(p, q), 0.5f), -best);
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

bool opx_world_shapes_touch(const OPXWorldShape* a, const OPXWorldShape* b, OPXManifold* out) {
    if (a->sphere && b->sphere) {
        OPXContact c;
        if (!opx_sphere_vs_sphere(a->centre, a->radius, b->centre, b->radius, &c)) return false;
        one_point(out, c.normal, c.contactPoint, c.depth);
        return true;
    }
    if (!a->sphere && !b->sphere) return box_vs_box(a, b, out);
    if (!a->sphere) return box_vs_sphere(a, b, out);
    if (!box_vs_sphere(b, a, out)) return false;
    out->normal = vec3_neg(out->normal);   // from A to B
    return true;
}

// ── Rays ──────────────────────────────────────────────────────────────────────

bool opx_world_shape_ray(const OPXWorldShape* s, Vec3 from, Vec3 way, float* t, Vec3* normal) {
    Vec3 start = vec3_sub(from, s->centre);
    Vec3 back = vec3_neg(vec3_norm(way));   // the normal of a ray that starts inside
    if (s->sphere) {
        float a = vec3_dot(way, way), b = vec3_dot(start, way), c = vec3_dot(start, start) - s->radius * s->radius;
        if (c <= 0.0f) { *t = 0.0f; *normal = back; return true; }
        float root = b * b - a * c;
        if (a <= 0.0f || b >= 0.0f || root < 0.0f) return false;
        *t = (-b - sqrtf(root)) / a;
        *normal = vec3_norm(vec3_add(start, vec3_scale(way, *t)));
        return *t <= 1.0f;
    }
    start = to_local(s, start);
    Vec3 dir = to_local(s, way);
    float enter = 0.0f, leave = 1.0f;
    int axis = -1;
    for (int k = 0; k < 3; k++) {
        if (fabsf(dir.v[k]) < 1e-12f) {
            if (fabsf(start.v[k]) > s->half[k]) return false;
            continue;
        }
        float in  = (-copysignf(s->half[k], dir.v[k]) - start.v[k]) / dir.v[k];
        float out = ( copysignf(s->half[k], dir.v[k]) - start.v[k]) / dir.v[k];
        if (in > enter) { enter = in; axis = k; }
        if (out < leave) leave = out;
        if (enter > leave) return false;
    }
    *t = enter;
    *normal = axis < 0 ? back : vec3_scale(s->axis[axis], dir.v[axis] > 0.0f ? -1.0f : 1.0f);
    return true;
}
