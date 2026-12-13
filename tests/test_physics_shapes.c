// Unit tests for the shapes of the physics world: building solids, touching and rays. Looks at the
// engine's inside, so that every answer can be compared with a slow but simple way to find it.
#include "../src/physics/physics_internal.h"
#include <stdio.h>
#include <stdlib.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            if (failures++ < 20) fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                        \
    } while (0)

static bool near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static unsigned seed = 5;
static float between(float lo, float hi) {
    seed = seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(seed >> 16) / 65535.0f;
}
static Vec3 somewhere(float reach) {
    float x = between(-reach, reach), y = between(-reach, reach);
    return vec3(x, y, between(-reach, reach));
}
static Quat some_turn(void) {
    Vec3 axis = vec3_norm(vec3_add(somewhere(1), vec3(0.01f, 0, 0)));
    return quat_axis_angle(axis, between(-3.1f, 3.1f));
}

// ── Solids ────────────────────────────────────────────────────────────────────

static void check_solid(const OPXHull* h, const Vec3* points, int count, float size) {
    CHECK(h->pointCount - h->edgeCount + h->faceCount == 2);
    CHECK(h->firstCorner[h->faceCount] == 2 * h->edgeCount);
    for (int f = 0; f < h->faceCount; f++) {
        CHECK(near(vec3_len(h->normals[f]), 1, 1e-4f));
        for (int i = 0; i < count; i++) CHECK(vec3_dot(h->normals[f], points[i]) <= h->limits[f] + size * 2e-3f);
    }
    CHECK(h->volume > 0 && h->innerRadius > 0);
}

static int cube(Vec3* out, Vec3 half, Quat turn) {
    for (int i = 0; i < 8; i++)
        out[i] = quat_rotate(turn, vec3(i & 1 ? half.x : -half.x, i & 2 ? half.y : -half.y, i & 4 ? half.z : -half.z));
    return 8;
}

static void test_solids(void) {
    const char* why;
    Vec3 p[OPX_HULL_MAX_POINTS];

    // A box, also when it is turned and its corners are rounded: always six sides
    for (int round = 0; round < 500; round++) {
        Vec3 half = round == 0 ? vec3(1, 1, 1) : vec3(between(0.05f, 2), between(0.05f, 2), between(0.05f, 2));
        OPXHull* h = opx_hull_make(p, cube(p, half, round == 0 ? quat_identity() : some_turn()), &why);
        CHECK(h != NULL);
        if (!h) continue;
        check_solid(h, p, 8, 4);
        CHECK(h->pointCount == 8 && h->faceCount == 6 && h->edgeCount == 12);
        CHECK(near(h->volume, 8 * half.x * half.y * half.z, 0.01f * h->volume) && vec3_len(h->centre) < 1e-3f);
        CHECK(near(h->innerRadius, fminf(half.x, fminf(half.y, half.z)), 2e-3f));
        CHECK(near(h->spread[0] + h->spread[1] + h->spread[2], vec3_dot(half, half) / 3, 0.01f * vec3_dot(half, half)));
        if (round == 0) {   // the box the engine has ready is the same one
            for (int f = 0; f < 6; f++) {
                int match = -1;
                for (int g = 0; g < 6; g++) if (vec3_dot(h->normals[f], opx_box_hull.normals[g]) > 0.99f) match = g;
                CHECK(match >= 0);
                for (int c = opx_box_hull.firstCorner[match]; c < opx_box_hull.firstCorner[match + 1]; c++)
                    CHECK(near(vec3_dot(opx_box_hull.points[opx_box_hull.corners[c]], h->normals[f]), 1, 1e-5f));
            }
            for (int e = 0; e < 12; e++) {
                const OPXHullEdge* edge = &opx_box_hull.edges[e];
                Vec3 along = vec3_sub(opx_box_hull.points[edge->to], opx_box_hull.points[edge->from]);
                CHECK(vec3_dot(vec3_cross(opx_box_hull.normals[edge->left], opx_box_hull.normals[edge->right]), along) > 0);
            }
        }
        free(h);
    }

    // Any cloud of points: nothing may stick out. Some on purpose double, in a line or in a plane.
    for (int round = 0; round < 3000; round++) {
        int count = 4 + (int)between(0, 28.99f);
        float size = round % 3 == 0 ? 0.01f : round % 3 == 1 ? 1 : 500;
        for (int i = 0; i < count; i++) {
            p[i] = somewhere(size);
            if (round % 5 == 0) for (int k = 0; k < 3; k++) p[i].v[k] = roundf(p[i].v[k] / size * 2) * size / 2;   // on a coarse grid
            if (round % 5 == 1) p[i] = vec3_scale(vec3_norm(p[i]), size);                                          // on a ball
            if (round % 7 == 0 && i > 2 && i % 2) p[i] = vec3_lerp(p[i - 1], p[i - 2], between(0, 1));
        }
        OPXHull* h = opx_hull_make(p, count, &why);
        if (round % 5 != 0) CHECK(h != NULL || round % 7 == 0);
        if (h) check_solid(h, p, count, size);
        free(h);
    }

    // What is inside is left out, and flat things are refused
    cube(p, vec3(1, 1, 1), quat_identity());
    p[8] = vec3(0.2f, 0.1f, 0); p[9] = vec3(1, 0, 0); p[10] = vec3(1, 1, 0);
    OPXHull* h = opx_hull_make(p, 11, &why);
    CHECK(h && h->pointCount == 8 && h->faceCount == 6);
    free(h);
    for (int i = 0; i < 12; i++) p[i] = vec3(cosf((float)i), sinf((float)i), 2);
    CHECK(opx_hull_make(p, 12, &why) == NULL);
    for (int i = 0; i < 12; i++) p[i] = vec3(1, 2, 3);
    CHECK(opx_hull_make(p, 12, &why) == NULL);
    for (int i = 0; i < 12; i++) p[i] = vec3((float)i, (float)i, (float)i);
    CHECK(opx_hull_make(p, 12, &why) == NULL);
    CHECK(opx_hull_make(p, 3, &why) == NULL && opx_hull_make(p, 33, &why) == NULL && opx_hull_make(NULL, 5, &why) == NULL);
    p[4].y = NAN;
    CHECK(opx_hull_make(p, 12, &why) == NULL);

    // A pyramid with a corner at the body's position: centre a quarter up, like the books say
    p[0] = vec3(0, 0, 0); p[1] = vec3(1, 0, 0); p[2] = vec3(0, 1, 0); p[3] = vec3(0, 0, 1);
    h = opx_hull_make(p, 4, &why);
    CHECK(h && near(h->volume, 1 / 6.0f, 1e-5f) && near(h->centre.x, 0.25f, 1e-5f) && near(h->centre.z, 0.25f, 1e-5f));
    CHECK(h && near(h->spread[0], 0.1f, 1e-5f) && near(h->spread[3], 0.05f, 1e-5f));
    free(h);
}

// ── Touching ──────────────────────────────────────────────────────────────────

static OPXWorldShape shape_at(OPXCollider c, Vec3 at, Quat turn) {
    OPXRigidBody b = {.position = at, .rotation = turn};
    return opx_world_shape(&b, &c);
}

static float deepest(const OPXManifold* m) {
    float d = 0;
    for (int i = 0; i < m->count; i++) d = fmaxf(d, m->depth[i]);
    return d;
}

// The same box, once as a box and once as a hull, must give the same answers
static void test_hull_like_box(void) {
    int touched = 0, apart = 0;
    for (int round = 0; round < 40000; round++) {
        Vec3 halfA = vec3(between(0.1f, 1), between(0.1f, 1), between(0.1f, 1));
        Vec3 halfB = vec3(between(0.1f, 1), between(0.1f, 1), between(0.1f, 1)), p[8];
        const char* why;
        cube(p, halfB, quat_identity());
        OPXHull* hull = opx_hull_make(p, 8, &why);
        OPXCollider boxA = {.type = OPX_COLLIDER_BOX, .aabb = {halfA}}, boxB = {.type = OPX_COLLIDER_BOX, .aabb = {halfB}};
        OPXCollider hullB = {.type = OPX_COLLIDER_HULL, .hull = hull};
        Quat turnA = round % 3 == 0 ? quat_identity() : some_turn(), turnB = round % 3 == 1 ? turnA : some_turn();
        Vec3 at = somewhere(1.5f);
        OPXWorldShape a = shape_at(boxA, vec3_zero(), turnA), b = shape_at(boxB, at, turnB), h = shape_at(hullB, at, turnB);
        OPXManifold m, n, back;
        bool one = opx_world_shapes_touch(&a, &b, &m), two = opx_world_shapes_touch(&a, &h, &n);
        one ? touched++ : apart++;
        if (one != two) CHECK(deepest(one ? &m : &n) < 1e-3f);
        if (one && two) {
            // Where two directions are about as good they may choose differently, but not for a worse one
            CHECK(near(deepest(&m), deepest(&n), 0.12f * deepest(&m) + 2e-3f));
            CHECK(near(vec3_len(n.normal), 1, 1e-3f));
            CHECK(opx_world_shapes_touch(&h, &a, &back) && near(deepest(&back), deepest(&n), 0.12f * deepest(&n) + 2e-3f));
            // Moving B out by what it says takes them apart
            OPXWorldShape moved = h;
            moved.centre = vec3_add(h.centre, vec3_scale(n.normal, deepest(&n) + 2e-3f));
            CHECK(!opx_world_shapes_touch(&a, &moved, &back) || deepest(&back) < 2e-3f);
        }
        free(hull);
    }
    CHECK(touched > 5000 && apart > 5000);
}

// Random hulls: moving them out must take them apart, and every point lies on both
static void test_hulls(void) {
    int touched = 0;
    for (int round = 0; round < 8000; round++) {
        OPXHull* h[2];
        OPXWorldShape s[2];
        const char* why;
        for (int i = 0; i < 2; i++) {
            Vec3 p[16];
            int count = 4 + (int)between(0, 12.9f);
            for (int k = 0; k < count; k++) p[k] = somewhere(1);
            h[i] = opx_hull_make(p, count, &why);
            s[i] = shape_at((OPXCollider){.type = OPX_COLLIDER_HULL, .hull = h[i]}, i ? somewhere(1.2f) : vec3_zero(), some_turn());
        }
        OPXManifold m, again;
        if (h[0] && h[1] && opx_world_shapes_touch(&s[0], &s[1], &m)) {
            touched++;
            CHECK(m.count >= 1 && m.count <= OPX_MANIFOLD_MAX);
            again = m;   // a few times: sharp points may be deeper beside the side than above it
            int tries = 0;
            do s[1].centre = vec3_add(s[1].centre, vec3_scale(again.normal, deepest(&again) + 1e-3f));
            while (opx_world_shapes_touch(&s[0], &s[1], &again) && ++tries < 12);
            CHECK(tries < 12);
        } else if (h[0] && h[1]) {   // they say they are apart: then no corner of one is inside the other
            for (int i = 0; i < h[1]->pointCount; i++) {
                Vec3 w = s[1].centre;
                for (int k = 0; k < 3; k++) w = vec3_add(w, vec3_scale(s[1].axis[k], h[1]->points[i].v[k]));
                OPXWorldShape dot = {.kind = OPX_SHAPE_SPHERE3, .centre = w, .radius = 1e-4f};
                CHECK(!opx_world_shapes_touch(&s[0], &dot, &again) || deepest(&again) < 1e-3f);
            }
        }
        free(h[0]);
        free(h[1]);
    }
    CHECK(touched > 1000);
}

// A capsule is many balls in a row, so it must do what the closest of those does
static void test_capsules(void) {
    int touched = 0, flat = 0;
    for (int round = 0; round < 6000; round++) {
        float radius = between(0.05f, 0.5f), half = between(0, 1);
        OPXCollider capsule = {.type = OPX_COLLIDER_CAPSULE, .capsule = {radius, half}}, other;
        Vec3 p[8];
        const char* why;
        OPXHull* hull = opx_hull_make(p, cube(p, vec3(0.5f, 0.7f, 0.3f), quat_identity()), &why);
        int kind = round % 4;
        if (kind == 0) other = (OPXCollider){.type = OPX_COLLIDER_BOX, .aabb = {vec3(0.5f, 0.7f, 0.3f)}};
        else if (kind == 1) other = (OPXCollider){.type = OPX_COLLIDER_HULL, .hull = hull};
        else if (kind == 2) other = (OPXCollider){.type = OPX_COLLIDER_SPHERE, .sphere = {0.6f}};
        else other = (OPXCollider){.type = OPX_COLLIDER_CAPSULE, .capsule = {0.3f, 0.8f}};
        Quat turn = some_turn();
        OPXWorldShape o = shape_at(other, vec3_zero(), turn);
        OPXWorldShape c = shape_at(capsule, somewhere(1.3f), round % 5 == 0 ? turn : some_turn());
        OPXManifold m, n, best = {0};
        bool ball = false;
        for (int i = 0; i <= 400; i++) {
            OPXWorldShape b = {.kind = OPX_SHAPE_SPHERE3, .radius = radius};
            b.centre = vec3_add(c.centre, vec3_scale(c.axis[1], half * ((float)i / 200 - 1)));
            if (!opx_world_shapes_touch(&o, &b, &n)) continue;
            if (!ball || n.depth[0] > best.depth[0]) best = n;
            ball = true;
        }
        bool hit = opx_world_shapes_touch(&o, &c, &m);
        if (hit != ball) CHECK(hit && deepest(&m) < 0.01f);
        if (hit && ball) {
            touched++;
            if (m.count == 2) flat++;
            if (best.depth[0] < radius * 0.95f) {   // only the skin touches: there is one right answer
                CHECK(near(deepest(&m), best.depth[0], 0.02f));
                CHECK(vec3_dot(m.normal, best.normal) > 0.97f);
            }
            CHECK(opx_world_shapes_touch(&c, &o, &n) && vec3_dot(n.normal, m.normal) < -0.99f);
        }
        free(hull);
    }
    CHECK(touched > 1000 && flat > 100);
}

// ── Rays ──────────────────────────────────────────────────────────────────────

// Compares with walking along the ray in small steps
static void test_rays(void) {
    int hits = 0;
    for (int round = 0; round < 4000; round++) {
        Vec3 p[12];
        for (int i = 0; i < 12; i++) p[i] = somewhere(0.8f);
        const char* why;
        OPXHull* hull = opx_hull_make(p, 12, &why);
        OPXCollider c;
        int kind = round % 4;
        if (kind == 0) c = (OPXCollider){.type = OPX_COLLIDER_BOX, .aabb = {vec3(0.5f, 0.7f, 0.1f)}};
        else if (kind == 1) c = (OPXCollider){.type = OPX_COLLIDER_HULL, .hull = hull};
        else if (kind == 2) c = (OPXCollider){.type = OPX_COLLIDER_SPHERE, .sphere = {0.6f}};
        else c = (OPXCollider){.type = OPX_COLLIDER_CAPSULE, .capsule = {0.3f, 0.5f}};
        OPXWorldShape s = shape_at(c, vec3_zero(), some_turn());
        float radius = round % 8 < 4 ? 0.0f : between(0.02f, 0.4f), t;
        Vec3 from = somewhere(2.5f), way = vec3_sub(somewhere(0.8f), from), normal;
        way = vec3_scale(way, between(0.4f, 2));
        bool hit = opx_world_shape_ray(&s, from, way, radius, &t, &normal);
        float length = vec3_len(way), first = -1;
        OPXManifold m;
        for (int i = 0; i <= 2000 && first < 0; i++) {
            OPXWorldShape b = {.kind = OPX_SHAPE_SPHERE3, .radius = radius + 1e-5f, .centre = vec3_add(from, vec3_scale(way, (float)i / 2000))};
            if (opx_world_shapes_touch(&s, &b, &m)) first = (float)i / 2000;
        }
        if (hit && first >= 0) {
            hits++;
            CHECK(near(t, first, 1.0f / 2000 + 2e-3f / length));
            CHECK(t <= 0 || vec3_dot(normal, way) < 1e-3f * length);
            CHECK(near(vec3_len(normal), 1, 1e-3f));
        } else if (hit != (first >= 0)) {   // only just past a corner, between two steps
            OPXWorldShape b = {.kind = OPX_SHAPE_SPHERE3, .radius = radius + 0.02f, .centre = vec3_add(from, vec3_scale(way, hit ? t : first))};
            CHECK(opx_world_shapes_touch(&s, &b, &m) && deepest(&m) < 0.03f);
        }
        free(hull);
    }
    CHECK(hits > 1000);
}

// The ball inside a shape may not stick out
static void test_cores(void) {
    for (int round = 0; round < 2000; round++) {
        Vec3 p[12];
        for (int i = 0; i < 12; i++) p[i] = somewhere(0.8f);
        const char* why;
        OPXHull* hull = opx_hull_make(p, 12, &why);
        OPXCollider c = {.type = OPX_COLLIDER_HULL, .hull = hull};
        if (round % 2) c = (OPXCollider){.type = OPX_COLLIDER_BOX, .aabb = {vec3(between(0.1f, 2), between(0.1f, 2), between(0.1f, 2))}};
        OPXWorldShape s = shape_at(c, somewhere(3), some_turn());
        OPXCore core = opx_world_shape_core(&s);
        CHECK(core.radius > 0);
        for (int i = 0; i < 30; i++) {
            Vec3 edge = vec3_add(core.end[i % 2], vec3_scale(vec3_norm(somewhere(1)), core.radius * 0.99f)), normal;
            float t;
            CHECK(opx_world_shape_ray(&s, edge, vec3(0, 0, 1e-3f), 0, &t, &normal) && t == 0);
        }
        free(hull);
    }
}

int main(void) {
    test_solids();
    test_hull_like_box();
    test_hulls();
    test_capsules();
    test_rays();
    test_cores();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
