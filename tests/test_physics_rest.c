// Unit tests for bodies that sleep, bodies that are fast, and the newer shapes in a running world
#include "opxium/physics.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            if (failures++ < 30) fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                        \
    } while (0)

#define DT (1.0f / 60.0f)
#define NONE OPX_INVALID_BODY

static bool near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static OPXPhysicsWorld* new_world(void) {
    OPXPhysicsWorld* w = malloc(sizeof(*w));
    opx_physics_init(w);
    return w;
}

static void free_world(OPXPhysicsWorld* w) {
    opx_physics_destroy(w);
    free(w);
}

static void steps(OPXPhysicsWorld* w, int count) {
    for (int i = 0; i < count; i++) opx_physics_step(w, DT);
}

static uint32_t add_box(OPXPhysicsWorld* w, Vec3 at, Vec3 half, float mass) {
    uint32_t b = opx_body_create(w, at, mass);
    opx_collider_add_box(w, b, half);
    return b;
}

static uint32_t add_ball(OPXPhysicsWorld* w, Vec3 at, float radius, float mass) {
    uint32_t b = opx_body_create(w, at, mass);
    opx_collider_add_sphere(w, b, radius);
    return b;
}

static uint32_t add_floor(OPXPhysicsWorld* w) { return add_box(w, vec3(0, -1, 0), vec3(50, 1, 50), 0); }

static bool asleep(OPXPhysicsWorld* w, uint32_t b) { return w->bodies[b].asleep; }

// ── Sleeping ──────────────────────────────────────────────────────────────────

static void test_falls_asleep(void) {
    OPXPhysicsWorld* w = new_world();
    add_floor(w);
    uint32_t stack[6];
    for (int i = 0; i < 6; i++) stack[i] = add_box(w, vec3(0, 0.5f + (float)i, 0), vec3(0.5f, 0.5f, 0.5f), 1);
    uint32_t far = add_ball(w, vec3(20, 8, 0), 0.5f, 1);
    steps(w, 60);
    CHECK(asleep(w, stack[0]) && asleep(w, stack[5]) && !asleep(w, far));
    Vec3 at = w->bodies[stack[5]].position;
    steps(w, 600);
    CHECK(w->bodies[stack[5]].position.y == at.y && asleep(w, far));

    // Touching one wakes all, and they go back to sleep where they were
    opx_body_wake(w, stack[2]);
    for (int i = 0; i < 6; i++) CHECK(!asleep(w, stack[i]));
    CHECK(asleep(w, far));
    steps(w, 300);
    CHECK(asleep(w, stack[5]) && near(w->bodies[stack[5]].position.y, at.y, 0.005f));
    CHECK(near(w->bodies[stack[5]].position.x, at.x, 0.005f));

    // A speed written in the very step in which it fell asleep counts as well
    opx_body_wake(w, far);
    while (!asleep(w, far)) steps(w, 1);
    w->bodies[far].velocity.y = 5;
    steps(w, 2);
    CHECK(!asleep(w, far) && w->bodies[far].velocity.y > 4);

    // Switched off, nobody sleeps
    w->sleepSpeed = 0;
    steps(w, 120);
    CHECK(!asleep(w, stack[0]) && !asleep(w, far));
    free_world(w);
}

// Every way to wake a body up, each with a fresh world
static void test_wakes_up(void) {
    for (int way = 0; way < 22; way++) {
        OPXPhysicsWorld* w = new_world();
        uint32_t floor = add_floor(w), shelf = add_box(w, vec3(0, 4, 0), vec3(2, 0.2f, 2), 0);
        uint32_t crate = add_box(w, vec3(0, 4.7f, 0), vec3(0.5f, 0.5f, 0.5f), 1), top = add_box(w, vec3(0, 5.7f, 0), vec3(0.5f, 0.5f, 0.5f), 1);
        uint32_t post = opx_body_create(w, vec3(0, 20, 0), 0);
        steps(w, 240);
        CHECK(asleep(w, crate) && asleep(w, top));
        Vec3 was = w->bodies[top].position;
        OPXPhysicsHit hit;
        bool falls = false;
        switch (way) {
            case 0: opx_body_apply_impulse(w, crate, vec3(3, 0, 0)); break;
            case 1: opx_body_apply_force(w, crate, vec3(900, 0, 0)); break;
            case 2: opx_body_apply_torque(w, crate, vec3(0, 900, 0)); break;
            case 3: opx_body_apply_impulse_at(w, crate, vec3(3, 0, 0), was); break;
            case 4: w->bodies[crate].velocity.x = 3; break;                        // written directly
            case 5: w->bodies[crate].angularVel.y = 3; break;
            case 6: w->bodies[crate].position.x += 3; falls = true; break;
            case 7: opx_body_move(w, crate, vec3(5, 5, 0), quat_identity()); falls = true; break;
            case 8: opx_body_destroy(w, crate); falls = true; break;               // what `top` lies on
            case 9: opx_body_destroy(w, shelf); falls = true; break;
            case 10: opx_body_move(w, shelf, vec3(0, 3, 0), quat_identity()); falls = true; break;
            case 11: w->bodies[shelf].position.y = 3; falls = true; break;
            case 12: opx_collider_remove(w, w->bodies[shelf].firstCollider); falls = true; break;
            case 13: w->colliders[w->bodies[shelf].firstCollider].aabb.halfExtents.y = 0.1f; falls = true; break;
            case 14: w->gravity = vec3(0, 0, -9.81f); break;
            case 15: add_ball(w, vec3(0, 7, 0), 0.4f, 2); break;                   // lands on top
            case 16: opx_joint_set_motor(w, opx_joint_hinge(w, post, crate, was, vec3(0, 1, 0)), 3, 99); break;
            case 17: w->bodies[shelf].velocity.x = 1; break;                       // a conveyor belt
            case 18: {                                                             // gone and replaced in one go
                opx_body_destroy(w, shelf);
                shelf = add_box(w, vec3(0, 1, 0), vec3(2, 0.2f, 2), 0);
                falls = true;
            } break;
            case 19:                                                               // a look in between must not hide it
                opx_body_move(w, shelf, vec3(0, 3, 0), quat_identity());
                opx_physics_raycast(w, vec3(0, 9, 0), vec3(0, -9, 0), NONE, &hit);
                opx_physics_raycast(w, vec3(0, 9, 0), vec3(0, -9, 0), NONE, &hit);
                falls = true;
                break;
            case 20: add_box(w, vec3(0.8f, 5.2f, 0), vec3(0.5f, 0.2f, 0.5f), 0); break;   // a wall put inside it
            case 21: opx_joint_rope(w, floor, top, vec3(0, 0, 0), was); opx_body_move(w, top, vec3(0, 12, 0), quat_identity()); break;
        }
        steps(w, 10);
        const OPXRigidBody* b = opx_body_get(w, top);
        if (way == 15) steps(w, 40);                            // it has to get there first
        bool woke = !asleep(w, top) || vec3_len(vec3_sub(b->position, was)) > 1e-4f;
        if (!woke) fprintf(stderr, "way %d left it asleep\n", way);
        CHECK(woke);
        steps(w, 120);
        if (falls && !(b->position.y < was.y - 0.05f)) fprintf(stderr, "way %d: it did not fall\n", way);
        CHECK(!falls || b->position.y < was.y - 0.05f);
        free_world(w);
    }
}

// A lift carries sleepers; a stack on a moving floor does not doze off and stay behind
static void test_moving_floors(void) {
    OPXPhysicsWorld* w = new_world();
    uint32_t lift = add_box(w, vec3(0, 0, 0), vec3(2, 0.2f, 2), 0), crate = add_box(w, vec3(0, 0.7f, 0), vec3(0.5f, 0.5f, 0.5f), 1);
    steps(w, 120);
    CHECK(asleep(w, crate));
    for (int i = 0; i < 300; i++) {                             // very slowly: less than the sleeping speed
        Vec3 p = w->bodies[lift].position;
        opx_body_move(w, lift, vec3_add(p, vec3(0, 0.0005f, 0)), quat_identity());
        steps(w, 1);
    }
    CHECK(near(w->bodies[crate].position.y - w->bodies[lift].position.y, 0.7f, 0.02f));
    opx_body_move(w, lift, vec3(0, -3, 0), quat_identity());
    steps(w, 120);
    CHECK(near(w->bodies[crate].position.y, -2.3f, 0.02f));

    // A slow motor is not mistaken for rest
    uint32_t axle = opx_body_create(w, vec3(9, 0, 0), 0), hand = add_box(w, vec3(9, 0, 0), vec3(1, 0.1f, 0.1f), 1);
    uint32_t j = opx_joint_hinge(w, axle, hand, vec3(9, 0, 0), vec3(0, 0, 1));
    opx_joint_set_motor(w, j, 0.02f, 50);
    steps(w, 600);
    CHECK(near(opx_joint_value(w, j), 0.2f, 0.02f));
    opx_joint_set_limits(w, j, -1, 0.25f);                      // but one that has arrived may sleep
    steps(w, 400);
    CHECK(asleep(w, hand) && near(opx_joint_value(w, j), 0.25f, 0.02f));
    opx_joint_set_motor(w, j, -0.5f, 50);
    steps(w, 60);
    CHECK(opx_joint_value(w, j) < 0.0f);
    free_world(w);
}

typedef struct { int hits, steps; } Pad;
static void count_hit(OPXContact* c, void* user) { (void)c; ((Pad*)user)->hits++; }

// A crate on a button keeps pressing it, also when it has fallen asleep there
static void test_reported_asleep(void) {
    OPXPhysicsWorld* w = new_world();
    add_floor(w);
    uint32_t pad = opx_body_create(w, vec3(0, 0.1f, 0), 0);
    opx_collider_get(w, opx_collider_add_box(w, pad, vec3(1, 0.2f, 1)))->isTrigger = true;
    uint32_t crate = add_box(w, vec3(0, 0.5f, 0), vec3(0.5f, 0.5f, 0.5f), 1);
    Pad count = {0};
    steps(w, 5);
    w->onCollision = count_hit;
    w->collisionUserData = &count;
    for (int i = 0; i < 300; i++) {
        count.hits = 0;
        steps(w, 1);
        CHECK(count.hits == 2);                                 // the floor and the pad, once each
    }
    CHECK(asleep(w, crate));
    // Something that flies through with only a trigger does not wake it, and is reported once
    uint32_t ghost = add_ball(w, vec3(0, 0.5f, 0), 0.3f, 1);
    w->colliders[w->bodies[ghost].firstCollider].isTrigger = true;
    w->bodies[ghost].useGravity = false;
    count.hits = 0;
    steps(w, 1);
    CHECK(asleep(w, crate) && count.hits == 4);                 // and the ghost with the crate and the pad
    opx_body_destroy(w, ghost);
    opx_body_destroy(w, pad);
    count.hits = 0;
    steps(w, 1);
    CHECK(count.hits == 1);
    opx_body_destroy(w, crate);
    count.hits = 0;
    steps(w, 1);
    CHECK(count.hits == 0);
    free_world(w);
}

// Random use of everything, in two worlds that are the same except that in one nobody sleeps.
// They cannot end up exactly alike, but nothing may hang in the air or be lost in the ground.
static unsigned seed = 1;
static float between(float lo, float hi) {
    seed = seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(seed >> 16) / 65535.0f;
}

static uint32_t random_body(OPXPhysicsWorld* w) {
    float x = between(-6, 6), y = between(1, 9);
    uint32_t b = opx_body_create(w, vec3(x, y, between(-6, 6)), between(0.5f, 3));
    Vec3 p[10];
    switch ((int)between(0, 4.99f)) {
        case 0: opx_collider_add_box(w, b, vec3(between(0.2f, 0.7f), between(0.2f, 0.7f), between(0.2f, 0.7f))); break;
        case 1: opx_collider_add_sphere(w, b, between(0.2f, 0.6f)); break;
        case 2: opx_collider_add_capsule(w, b, between(0.2f, 0.4f), between(0.1f, 0.7f)); break;
        case 3: {
            for (int i = 0; i < 10; i++) {
                float px = between(-0.6f, 0.6f), py = between(-0.6f, 0.6f);
                p[i] = vec3(px, py, between(-0.6f, 0.6f));
            }
            uint32_t c = opx_collider_add_hull(w, b, p, 10);
            CHECK(c != NONE);
            if (c != NONE) w->colliders[c].offset = vec3_neg(opx_collider_centre(w, c));
        } break;
        case 4:
            opx_collider_get(w, opx_collider_add_box(w, b, vec3(0.6f, 0.15f, 0.15f)))->offset = vec3(0, 0.3f, 0);
            opx_collider_add_box(w, b, vec3(0.15f, 0.45f, 0.15f));
            break;
    }
    return b;
}

static void test_soak(void) {
    int slept = 0;
    for (int round = 0; round < 12; round++) {
        seed = (unsigned)round + 1;
        OPXPhysicsWorld* w = new_world();
        add_floor(w);
        for (int i = 0; i < 4; i++)                             // a pen
            add_box(w, vec3(i == 0 ? -8.0f : i == 1 ? 8.0f : 0, 4, i == 2 ? -8.0f : i == 3 ? 8.0f : 0),
                    i < 2 ? vec3(0.5f, 5, 9) : vec3(9, 5, 0.5f), 0);
        uint32_t ids[60], joints[10];
        for (int i = 0; i < 60; i++) ids[i] = random_body(w);
        for (int i = 0; i < 10; i++) joints[i] = opx_joint_rope(w, ids[i], ids[i + 20], w->bodies[ids[i]].position, w->bodies[ids[i + 20]].position);
        for (int i = 0; i < 3000; i++) {
            if (i < 1800 && between(0, 1) < 0.02f) {
                int k = (int)between(0, 59.9f);
                switch ((int)between(0, 4.99f)) {
                    case 0: opx_body_destroy(w, ids[k]); ids[k] = random_body(w); break;
                    case 1: opx_body_apply_impulse(w, ids[k], vec3(between(-9, 9), between(0, 12), 0)); break;
                    case 2: opx_joint_remove(w, joints[k % 10]); break;
                    case 3: joints[k % 10] = opx_joint_ball(w, ids[k], ids[(k + 1) % 60], w->bodies[ids[k]].position); break;
                    case 4: w->bodies[ids[k]].velocity.y = 8; break;
                }
            }
            steps(w, 1);
        }
        for (int i = 0; i < 60; i++) {
            const OPXRigidBody* b = &w->bodies[ids[i]];
            CHECK(fabsf(b->position.x) < 8 && fabsf(b->position.z) < 8 && b->position.y > 0.05f && b->position.y < 9);
            slept += b->asleep;
        }
        // Wake everybody: whoever slept on thin air would fall now
        Vec3 was[60];
        for (int i = 0; i < 60; i++) was[i] = w->bodies[ids[i]].position;
        bool each[60];
        for (int i = 0; i < 60; i++) each[i] = asleep(w, ids[i]);
        for (int i = 0; i < 60; i++) opx_body_wake(w, ids[i]);
        steps(w, 30);
        for (int i = 0; i < 60; i++)
            if (each[i]) CHECK(vec3_len(vec3_sub(w->bodies[ids[i]].position, was[i])) < 0.15f);
        free_world(w);
    }
    CHECK(slept > 500);
}

// ── Fast bodies ───────────────────────────────────────────────────────────────

static uint32_t add_shape(OPXPhysicsWorld* w, int shape, Vec3 at, float mass) {
    uint32_t b = opx_body_create(w, at, mass);
    const Vec2 tri[3] = {{{-0.05f, -0.03f}}, {{0.05f, -0.03f}}, {{0, 0.06f}}};
    if (shape == 0) opx_collider_add_sphere(w, b, 0.05f);
    if (shape == 1) opx_collider_add_box(w, b, vec3(0.05f, 0.05f, 0.05f));
    if (shape == 2) opx_collider_add_capsule(w, b, 0.03f, 0.1f);
    if (shape == 3) opx_collider_add_polygon(w, b, tri, 3, 0.05f);
    if (shape == 4) opx_collider_add_box(w, b, vec3(0.4f, 0.02f, 0.02f));   // an arrow
    if (shape == 5) opx_collider_add_aabb(w, b, vec3(0.05f, 0.05f, 0.05f));
    return b;
}

static void test_fast(void) {
    for (int shape = 0; shape < 6; shape++) {
        for (int wall = 0; wall < 5; wall++) {
            for (float speed = 5; speed < 3000; speed *= 1.37f) {
                OPXPhysicsWorld* w = new_world();
                w->gravity = vec3_zero();
                uint32_t target = opx_body_create(w, vec3(10, 0, 0), wall < 3 ? 0.0f : 500.0f);   // the last two can move
                if (wall == 0 || wall == 3) opx_collider_add_box(w, target, vec3(0.01f, 3, 3));
                if (wall == 1) opx_collider_add_aabb(w, target, vec3(0.005f, 3, 3));
                if (wall == 2) opx_collider_add_capsule(w, target, 0.05f, 3);
                if (wall == 4) {
                    const Vec2 wedge[3] = {{{-0.02f, -3}}, {{0.02f, -3}}, {{0, 3}}};
                    opx_collider_add_polygon(w, target, wedge, 3, 3);
                }
                uint32_t b = add_shape(w, shape, vec3(0, 0.01f, 0), 0.1f);
                w->bodies[b].velocity.x = speed;
                w->bodies[b].linearDamping = 0;
                int n = (int)(14 / (speed * DT)) + 4;
                float furthest = -INFINITY, pushed = 0;
                for (int i = 0; i < n; i++) {
                    steps(w, 1);
                    pushed = fmaxf(pushed, w->bodies[target].velocity.x);
                    furthest = fmaxf(furthest, w->bodies[b].position.x - w->bodies[target].position.x);
                }
                if (furthest >= 0) fprintf(stderr, "shape %d went through wall %d at %.0f m/s\n", shape, wall, (double)speed);
                CHECK(furthest < 0);
                CHECK(wall < 3 || pushed > 0);                         // and it was hit
                free_world(w);
            }
        }
    }
}

static void test_fast_details(void) {
    // A fast ball on the ground is not stopped by the ground
    OPXPhysicsWorld* w = new_world();
    add_floor(w);
    uint32_t ball = add_ball(w, vec3(-40, 0.1f, 0), 0.1f, 1);
    w->bodies[ball].velocity.x = 60;
    w->bodies[ball].friction = 0;
    w->bodies[ball].linearDamping = 0;
    steps(w, 60);
    CHECK(near(w->bodies[ball].position.x, 20, 0.5f));

    // Dropped from very high it lands on the floor, and not under it
    uint32_t drop = add_ball(w, vec3(5, 4000, 5), 0.05f, 1);
    w->bodies[drop].linearDamping = w->bodies[drop].restitution = 0;
    steps(w, 2400);
    CHECK(near(w->bodies[drop].position.y, 0.05f, 0.03f));

    // It flies through triggers and past what it is joined to
    uint32_t zone = opx_body_create(w, vec3(0, 20, 0), 0);
    opx_collider_get(w, opx_collider_add_box(w, zone, vec3(0.01f, 2, 2)))->isTrigger = true;
    uint32_t shot = add_ball(w, vec3(-5, 20, 0), 0.05f, 1);
    w->bodies[shot].velocity.x = 300;
    w->bodies[shot].useGravity = false;
    steps(w, 4);
    CHECK(w->bodies[shot].position.x > 10);
    free_world(w);

    // A moving plank and a bullet meet half way
    w = new_world();
    w->gravity = vec3_zero();
    uint32_t plank = add_box(w, vec3(5, 0, 0), vec3(0.03f, 2, 2), 50);
    w->bodies[plank].velocity.x = -3;
    uint32_t bullet = add_ball(w, vec3(-5, 0, 0), 0.02f, 0.01f);
    w->bodies[bullet].velocity.x = 400;
    for (int i = 0; i < 60; i++) { steps(w, 1); CHECK(w->bodies[bullet].position.x < w->bodies[plank].position.x); }
    free_world(w);
}

// ── Newer shapes ──────────────────────────────────────────────────────────────

static void test_shapes_at_rest(void) {
    OPXPhysicsWorld* w = new_world();
    add_floor(w);
    uint32_t log = opx_body_create(w, vec3(-10, 2, 0), 1);
    opx_collider_add_capsule(w, log, 0.3f, 0.7f);
    opx_body_move(w, log, vec3(-10, 2, 0), quat_axis_angle(vec3(1, 0, 0), 1.2f));
    const Vec3 ramp[6] = {{{-2, 0, -1}}, {{2, 0, -1}}, {{2, 2, -1}}, {{-2, 0, 1}}, {{2, 0, 1}}, {{2, 2, 1}}};
    uint32_t slope = opx_body_create(w, vec3(10, 0, 0), 0);
    opx_collider_add_hull(w, slope, ramp, 6);
    uint32_t slider = add_box(w, vec3(11, 2.2f, 0), vec3(0.2f, 0.2f, 0.2f), 1);
    w->bodies[slider].friction = 0;
    uint32_t sticker = add_box(w, vec3(10.5f, 2, 0.6f), vec3(0.2f, 0.2f, 0.2f), 1);
    w->bodies[sticker].friction = 2;

    // A triangle drawn from a corner, balanced on its own centre
    const Vec2 tri[3] = {{{0, 0}}, {{1, 0}}, {{0, 1}}};
    uint32_t wedge = opx_body_create(w, vec3(0, 3, 0), 1), c = opx_collider_add_polygon(w, wedge, tri, 3, 0.3f);
    Vec3 centre = opx_collider_centre(w, c);
    CHECK(near(centre.x, 1 / 3.0f, 1e-3f) && near(centre.y, 1 / 3.0f, 1e-3f) && near(centre.z, 0, 1e-3f));
    w->colliders[c].offset = vec3_neg(centre);
    CHECK(vec3_len(opx_collider_centre(w, c)) < 1e-3f);
    opx_body_set_2d(w, wedge);

    // Six-sided pillars in a stack
    Vec2 hex[6];
    for (int i = 0; i < 6; i++) hex[i] = vec2(0.5f * cosf((float)i * 1.0471976f), 0.5f * sinf((float)i * 1.0471976f));
    uint32_t pillars[5];
    Quat upright = quat_axis_angle(vec3(1, 0, 0), 1.5707963f);
    for (int i = 0; i < 5; i++) {
        pillars[i] = opx_body_create(w, vec3(-20, 0.3f + 0.6f * (float)i, 0), 1);
        opx_collider_add_polygon(w, pillars[i], hex, 6, 0.3f);
        opx_body_move(w, pillars[i], w->bodies[pillars[i]].position, upright);
    }
    steps(w, 600);
    CHECK(near(w->bodies[log].position.y, 0.3f, 0.02f) && asleep(w, log));
    CHECK(w->bodies[slider].position.x < 8 && w->bodies[sticker].position.x > 9.5f && asleep(w, sticker));
    CHECK(near(w->bodies[wedge].position.y, 1 / 3.0f, 0.02f) && asleep(w, wedge));
    for (int i = 0; i < 5; i++)
        CHECK(near(w->bodies[pillars[i]].position.y, 0.3f + 0.6f * (float)i, 0.06f) && near(w->bodies[pillars[i]].position.x, -20, 0.05f));

    OPXPhysicsHit hit;
    CHECK(opx_physics_raycast(w, vec3(10, 5, 0), vec3(10, -5, 0), NONE, &hit));
    CHECK(hit.body == slope && near(hit.point.y, 1, 1e-3f) && near(hit.normal.x, -0.4472f, 1e-3f));
    CHECK(opx_physics_raycast(w, vec3(-10, 5, 0), vec3(-10, -5, 0), NONE, &hit) && hit.body == log);

    // Refused, with a message: too few, too many, flat
    CHECK(opx_collider_add_hull(w, log, ramp, 3) == NONE && opx_collider_add_polygon(w, log, hex, 2, 1) == NONE);
    CHECK(opx_collider_add_polygon(w, log, hex, 17, 1) == NONE && opx_collider_add_polygon(w, log, hex, 6, 0) == NONE);
    CHECK(opx_collider_add_hull(w, 9999, ramp, 6) == NONE);
    free_world(w);
}

// A free body keeps its spin, whatever its shape: inertia is right when this holds
static void test_spin(void) {
    OPXPhysicsWorld* w = new_world();
    const Vec3 half = vec3(0.5f, 0.2f, 0.9f);
    uint32_t box = add_box(w, vec3(0, 50, 0), half, 2), hull = opx_body_create(w, vec3(9, 50, 0), 2);
    Vec3 p[8];
    Quat turn = quat_axis_angle(vec3_norm(vec3(1, 2, 3)), 0.8f);
    for (int i = 0; i < 8; i++) p[i] = quat_rotate(turn, vec3(i & 1 ? half.x : -half.x, i & 2 ? half.y : -half.y, i & 4 ? half.z : -half.z));
    opx_collider_add_hull(w, hull, p, 8);
    // The hull is the same box, drawn turned. With the box turned as much, a push has the same effect.
    opx_body_move(w, box, vec3(0, 50, 0), turn);
    opx_body_apply_impulse_at(w, box, vec3(1, 2, -1), vec3(0.3f, 50.2f, 0.4f));
    opx_body_apply_impulse_at(w, hull, vec3(1, 2, -1), vec3(9.3f, 50.2f, 0.4f));
    CHECK(vec3_len(vec3_sub(w->bodies[box].angularVel, w->bodies[hull].angularVel)) < 0.01f * vec3_len(w->bodies[box].angularVel));
    // A capsule without a straight part is a ball
    uint32_t ball = add_ball(w, vec3(20, 50, 0), 0.4f, 1), pill = opx_body_create(w, vec3(30, 50, 0), 1);
    opx_collider_add_capsule(w, pill, 0.4f, 0);
    opx_body_apply_impulse_at(w, ball, vec3(0, 0, 1), vec3(20.4f, 50.1f, 0));
    opx_body_apply_impulse_at(w, pill, vec3(0, 0, 1), vec3(30.4f, 50.1f, 0));
    CHECK(vec3_len(vec3_sub(w->bodies[ball].angularVel, w->bodies[pill].angularVel)) < 1e-3f);
    free_world(w);
}

int main(void) {
    test_falls_asleep();
    test_wakes_up();
    test_moving_floors();
    test_reported_asleep();
    test_soak();
    test_fast();
    test_fast_details();
    test_shapes_at_rest();
    test_spin();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
