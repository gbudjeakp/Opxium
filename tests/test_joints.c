// Unit tests for joints: what they hold, what they leave free, limits, motors, springs, breaking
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

static void no_drag(OPXPhysicsWorld* w, uint32_t b) { w->bodies[b].linearDamping = w->bodies[b].angularDamping = 0; }

static float gap(OPXPhysicsWorld* w, uint32_t joint) {
    Vec3 a, b;
    opx_joint_points(w, joint, &a, &b);
    return vec3_len(vec3_sub(b, a));
}

static void test_storage(void) {
    OPXPhysicsWorld* w = new_world();
    uint32_t hub = opx_body_create(w, vec3_zero(), 0), ids[200], joints[200];
    for (int i = 0; i < 200; i++) {
        ids[i] = opx_body_create(w, vec3((float)i, 0, 0), 1);
        joints[i] = opx_joint_ball(w, i % 2 ? hub : ids[i], i % 2 ? ids[i] : hub, vec3_zero());
        CHECK(joints[i] == (uint32_t)i);
    }
    opx_joint_ball(w, ids[0], ids[1], vec3_zero());
    CHECK(opx_joint_ball(w, hub, hub, vec3_zero()) == NONE && opx_joint_ball(w, hub, 9999, vec3_zero()) == NONE);
    opx_joint_remove(w, joints[50]);
    opx_joint_remove(w, joints[50]);
    CHECK(!opx_joint_get(w, joints[50]) && opx_joint_get(w, joints[51]) && !opx_joint_get(w, 9999));
    CHECK(opx_joint_weld(w, ids[50], hub) == joints[50]);       // the id is used again
    opx_body_destroy(w, ids[0]);                                // takes both of its joints along
    CHECK(!opx_joint_get(w, joints[0]) && !opx_joint_get(w, 200) && opx_joint_get(w, joints[1]));
    opx_body_destroy(w, hub);
    for (int i = 0; i < 200; i++) CHECK(!opx_joint_get(w, joints[i]));
    for (int i = 1; i < 200; i++) CHECK(w->bodies[ids[i]].firstJoint == NONE);
    steps(w, 2);
    free_world(w);
}

static void test_pendulum(void) {
    // A ball on a stick of 1 metre takes 2 pi sqrt(1 / 9.81) = 2.006 seconds for a small swing
    for (int kind = 0; kind < 3; kind++) {
        OPXPhysicsWorld* w = new_world();
        uint32_t nail = opx_body_create(w, vec3(0, 5, 0), 0);
        uint32_t ball = add_ball(w, vec3(sinf(0.1f), 5 - cosf(0.1f), 0), 0.01f, 1);
        no_drag(w, ball);
        uint32_t j = kind == 0 ? opx_joint_rod(w, nail, ball, vec3(0, 5, 0), w->bodies[ball].position)
                   : kind == 1 ? opx_joint_ball(w, nail, ball, vec3(0, 5, 0))
                               : opx_joint_hinge(w, ball, nail, vec3(0, 5, 0), vec3(0, 0, 1));
        int crossings = 0, last = 0;
        float before = w->bodies[ball].position.x, furthest = 0;
        for (int i = 1; i <= 1200; i++) {
            steps(w, 1);
            float x = w->bodies[ball].position.x;
            if (before < 0 && x >= 0) { crossings++; last = i; }
            if (i > 1000) furthest = fmaxf(furthest, fabsf(x));
            before = x;
            CHECK(gap(w, j) < (kind == 0 ? 1.01f : 0.01f));
        }
        CHECK(crossings == 9 || crossings == 10);
        // The first crossing from left to right comes after three quarters of a swing
        CHECK(near((float)last * DT / ((float)crossings - 0.25f), 2.006f, 0.03f));
        CHECK(furthest > 0.085f && furthest < 0.102f);          // it neither dies nor gains
        free_world(w);
    }
}

static void test_chain(void) {
    OPXPhysicsWorld* w = new_world();
    uint32_t last = opx_body_create(w, vec3(0, 20, 0), 0), joints[15], link = 0;
    for (int i = 0; i < 15; i++) {                              // straight out to the side, then it falls
        link = opx_body_create(w, vec3((float)i * 0.5f + 0.25f, 20, 0), 1);
        opx_collider_add_capsule(w, link, 0.05f, 0.2f);
        opx_body_move(w, link, w->bodies[link].position, quat_axis_angle(vec3(0, 0, 1), 1.5707963f));
        joints[i] = opx_joint_ball(w, last, link, vec3((float)i * 0.5f, 20, 0));
        last = link;
    }
    float worst = 0;
    for (int i = 0; i < 1800; i++) {
        steps(w, 1);
        for (int k = 0; k < 15; k++) worst = fmaxf(worst, gap(w, joints[k]));
    }
    CHECK(worst < 0.25f);
    float rest = 0;
    for (int k = 0; k < 15; k++) rest = fmaxf(rest, gap(w, joints[k]));
    CHECK(rest < 0.02f);
    CHECK(near(w->bodies[link].position.y, 20 - 7.25f, 0.1f) && near(w->bodies[link].position.x, 0, 0.3f));
    free_world(w);
}

// Every link weighs 1 kg and has to hold up to 81
static void test_heavy_chain(void) {
    for (float mass = 1; mass < 100; mass *= 3) {
        OPXPhysicsWorld* w = new_world();
        uint32_t last = opx_body_create(w, vec3(0, 20, 0), 0), joints[9];
        for (int i = 0; i < 9; i++) {
            Vec3 at = vec3((float)i * 0.5f, 20, 0);
            uint32_t next = opx_body_create(w, vec3_add(at, vec3(i < 8 ? 0.25f : 0.5f, 0, 0)), i < 8 ? 1 : mass);
            opx_collider_add_sphere(w, next, i < 8 ? 0.1f : 0.5f);
            joints[i] = opx_joint_ball(w, last, next, at);
            last = next;
        }
        float worst = 0;
        for (int i = 0; i < 1800; i++) {
            steps(w, 1);
            for (int k = 0; k < 9; k++) worst = fmaxf(worst, gap(w, joints[k]));
        }
        CHECK(worst < 0.1f);
        CHECK(near(w->bodies[last].position.y, 15.5f, 0.05f));
        free_world(w);
    }
}

// Bodies of any weight joined at random, on the ground and in each other's way. Often the joints
// cannot all be right at once, but nothing may fly off.
static uint32_t seed;
static float any(float least, float most) {
    seed = seed * 1664525u + 1013904223u;
    return least + (most - least) * (float)(seed >> 8) / 16777215.0f;
}

static void test_tangles(void) {
    for (uint32_t round = 0; round < 80; round++) {
        seed = round;
        OPXPhysicsWorld* w = new_world();
        uint32_t ground = opx_body_create(w, vec3(0, -1, 0), 0), bodies[16];
        opx_collider_add_box(w, ground, vec3(50, 1, 50));
        int count = 4 + (int)(round % 13);
        for (int i = 0; i < count; i++) {
            bodies[i] = opx_body_create(w, vec3(any(-3, 3), any(1, 8), any(-3, 3)), powf(10, any(-0.7f, 1.5f)));
            opx_collider_add_box(w, bodies[i], vec3(any(0.1f, 0.6f), any(0.1f, 0.6f), any(0.1f, 0.6f)));
        }
        for (int i = 0; i < count * 3 / 2; i++) {
            uint32_t a = bodies[(int)any(0, (float)count - 0.01f)], b = bodies[(int)any(0, (float)count - 0.01f)];
            if (a == b) continue;
            Vec3 middle = vec3_scale(vec3_add(w->bodies[a].position, w->bodies[b].position), 0.5f);
            Vec3 axis = vec3(any(-1, 1), any(-1, 1), any(0.1f, 1));
            switch ((round + (uint32_t)i * (round & 1)) % 4) {   // every other round has one kind only
            case 0: opx_joint_ball(w, a, b, middle); break;
            case 1: opx_joint_hinge(w, a, b, middle, axis); break;
            case 2: opx_joint_slider(w, a, b, axis); break;
            case 3: opx_joint_weld(w, a, b); break;
            }
        }
        steps(w, 600);
        float fastest = 0;
        for (int i = 0; i < 120; i++) {
            steps(w, 1);
            for (int k = 0; k < count; k++) {
                float speed = vec3_len(w->bodies[bodies[k]].velocity);
                fastest = isfinite(speed) ? fmaxf(fastest, speed) : INFINITY;
            }
        }
        CHECK(fastest < 20);
        free_world(w);
    }
}

static void test_hinge(void) {
    OPXPhysicsWorld* w = new_world();
    // A door: an upright axis, so gravity does not turn it
    uint32_t post = opx_body_create(w, vec3(0, 1, 0), 0), door = add_box(w, vec3(0.5f, 1, 0), vec3(0.5f, 1, 0.05f), 10);
    uint32_t j = opx_joint_hinge(w, post, door, vec3(0, 1, 0), vec3(0, 1, 0));
    opx_joint_set_limits(w, j, -1.0f, 1.5f);
    opx_body_apply_impulse(w, door, vec3(0, 0, -60));
    float most = 0;
    for (int i = 0; i < 240; i++) {
        steps(w, 1);
        most = fmaxf(most, opx_joint_value(w, j));
        CHECK(near(w->bodies[door].position.y, 1, 0.02f) && gap(w, j) < 0.02f);
        Vec3 up = quat_rotate(w->bodies[door].rotation, vec3(0, 1, 0));
        CHECK(up.y > 0.999f);
    }
    CHECK(most > 1.45f && most < 1.56f);
    opx_body_apply_impulse(w, door, vec3(0, 0, 60));
    opx_body_apply_impulse(w, door, vec3(60, 0, 0));
    for (int i = 0; i < 240; i++) { steps(w, 1); CHECK(opx_joint_value(w, j) > -1.06f); }

    // A motor: reaches its speed when strong enough, and not when it is weak
    for (int strong = 0; strong < 2; strong++) {
        uint32_t axle = opx_body_create(w, vec3(9, 9, (float)strong * 9), 0);
        uint32_t wheel = add_box(w, vec3(9, 9, (float)strong * 9), vec3(1, 1, 0.1f), 5);
        uint32_t m = opx_joint_hinge(w, axle, wheel, w->bodies[wheel].position, vec3(0, 0, 1));
        opx_joint_set_motor(w, m, 6, strong ? 100.0f : 0.5f);
        steps(w, 60);
        CHECK(strong ? near(w->bodies[wheel].angularVel.z, 6, 0.1f) : w->bodies[wheel].angularVel.z < 1);
        steps(w, 600);                                          // many turns on it is still where it was
        CHECK(near(w->bodies[wheel].position.y, 9, 0.01f) && fabsf(opx_joint_value(w, m)) <= 3.15f);
        opx_joint_set_motor(w, m, 0, 100);                      // as a brake
        steps(w, 30);
        CHECK(near(w->bodies[wheel].angularVel.z, 0, 0.01f));
    }
    free_world(w);
}

static void test_slider(void) {
    OPXPhysicsWorld* w = new_world();
    uint32_t base = opx_body_create(w, vec3(0, 0, 0), 0), lift = add_box(w, vec3(3, 1, 0), vec3(1, 0.1f, 1), 20);
    uint32_t j = opx_joint_slider(w, base, lift, vec3(0, 1, 0));
    opx_joint_set_limits(w, j, 0, 4);
    opx_joint_set_motor(w, j, 2, 2000);
    uint32_t rider = add_box(w, vec3(3.6f, 1.4f, 0), vec3(0.3f, 0.3f, 0.3f), 10);   // off centre
    for (int i = 0; i < 240; i++) {
        steps(w, 1);
        const OPXRigidBody* b = &w->bodies[lift];
        CHECK(near(b->position.x, 3, 0.02f) && near(b->position.z, 0, 0.02f) && fabsf(b->rotation.z) < 0.02f);
        if (i == 60) CHECK(near(b->velocity.y, 2, 0.1f));
    }
    CHECK(near(opx_joint_value(w, j), 4, 0.03f) && near(w->bodies[rider].position.y, 5.4f, 0.05f));
    opx_joint_set_motor(w, j, -2, 2000);
    steps(w, 240);
    CHECK(near(opx_joint_value(w, j), 0, 0.03f) && near(w->bodies[rider].position.y, 1.4f, 0.05f));
    free_world(w);
}

static void test_weld_and_break(void) {
    OPXPhysicsWorld* w = new_world();
    uint32_t wall = add_box(w, vec3(0, 5, 0), vec3(0.5f, 0.5f, 0.5f), 0), beam = add_box(w, vec3(1.5f, 5, 0), vec3(1, 0.1f, 0.1f), 2);
    uint32_t j = opx_joint_weld(w, wall, beam);
    steps(w, 300);
    CHECK(near(w->bodies[beam].position.y, 5, 0.02f) && fabsf(w->bodies[beam].rotation.z) < 0.02f);
    opx_joint_get(w, j)->breakForce = 100;                      // it weighs 20 N
    steps(w, 60);
    CHECK(opx_joint_get(w, j) != NULL);
    add_box(w, vec3(1.5f, 8, 0), vec3(0.3f, 0.3f, 0.3f), 50);   // something heavy comes down on it
    steps(w, 120);
    CHECK(opx_joint_get(w, j) == NULL && w->bodies[beam].position.y < 0);

    // Two bodies welded in the air fall and spin as one
    uint32_t a = add_box(w, vec3(50, 50, 0), vec3(0.5f, 0.5f, 0.5f), 1), b = add_box(w, vec3(51.5f, 50, 0), vec3(0.5f, 0.5f, 0.5f), 3);
    opx_joint_weld(w, a, b);
    opx_body_apply_impulse_at(w, a, vec3(0, 5, 3), vec3(49.5f, 50, 0));
    for (int i = 0; i < 180; i++) {
        steps(w, 1);
        Vec3 apart = vec3_sub(w->bodies[b].position, w->bodies[a].position);
        CHECK(vec3_len(vec3_sub(apart, quat_rotate(w->bodies[a].rotation, vec3(1.5f, 0, 0)))) < 0.05f);
    }
    free_world(w);
}

static void test_ropes_and_springs(void) {
    OPXPhysicsWorld* w = new_world();
    uint32_t nail = opx_body_create(w, vec3(0, 10, 0), 0);
    uint32_t ball = add_ball(w, vec3(0, 8, 0), 0.1f, 1);
    no_drag(w, ball);
    uint32_t rope = opx_joint_rope(w, nail, ball, vec3(0, 10, 0), vec3(0, 8, 0));
    opx_body_move(w, ball, vec3(0, 9.5f, 0), quat_identity());  // slack: it falls freely at first
    steps(w, 20);
    CHECK(near(w->bodies[ball].velocity.y, -9.81f / 3, 0.01f));
    for (int i = 0; i < 300; i++) { steps(w, 1); CHECK(opx_joint_value(w, rope) < 2.03f); }
    CHECK(near(w->bodies[ball].position.y, 8, 0.02f));

    // A spring of 2 swings per second without damping, next to one that does not swing at all
    w->gravity = vec3_zero();
    uint32_t bob[2], springs[2];
    for (int i = 0; i < 2; i++) {
        Vec3 at = vec3(5.0f + (float)i * 5, 10, 0), hook = vec3_add(at, vec3(0, 2, 0));
        uint32_t top = opx_body_create(w, hook, 0);
        bob[i] = add_ball(w, at, 0.1f, 1.0f + (float)i * 9);
        no_drag(w, bob[i]);
        springs[i] = opx_joint_spring(w, top, bob[i], hook, at, 2, (float)i);
        opx_body_move(w, bob[i], vec3_add(at, vec3(0, -0.5f, 0)), quat_identity());
    }
    int swings = 0;
    float before = -0.5f, lowest = 0, overshoot = 0;
    for (int i = 0; i < 300; i++) {
        steps(w, 1);
        float y = w->bodies[bob[0]].position.y - 10;
        if (before < 0 && y >= 0) swings++;
        before = y;
        if (i < 60) lowest = fminf(lowest, y);
        overshoot = fmaxf(overshoot, w->bodies[bob[1]].position.y - 10);
    }
    CHECK(swings >= 9 && swings <= 10);
    CHECK(lowest > -0.51f && lowest < -0.2f && overshoot < 0.01f);
    CHECK(near(opx_joint_value(w, springs[1]), 2, 0.01f));
    opx_joint_set_spring(w, springs[0], 500, 0.1f);             // absurdly stiff: still no explosion
    for (int i = 0; i < 200; i++) { steps(w, 1); CHECK(fabsf(w->bodies[bob[0]].position.y - 10) < 1); }
    free_world(w);
}

static void test_car_and_bridge(void) {
    OPXPhysicsWorld* w = new_world();
    // 2D: a bridge of planks between two banks, and a car with two driven wheels that crosses it
    add_box(w, vec3(-10, -1, 0), vec3(10, 1, 1), 0);
    add_box(w, vec3(20, -1, 0), vec3(10, 1, 1), 0);
    uint32_t last = opx_body_create(w, vec3(0, -0.1f, 0), 0);
    for (int i = 0; i < 10; i++) {
        uint32_t plank = add_box(w, vec3((float)i + 0.5f, -0.1f, 0), vec3(0.48f, 0.1f, 1), 2);
        opx_body_set_2d(w, plank);
        opx_joint_hinge(w, last, plank, vec3((float)i, -0.1f, 0), vec3(0, 0, 1));
        last = plank;
    }
    opx_joint_hinge(w, last, opx_body_create(w, vec3(10, -0.1f, 0), 0), vec3(10, -0.1f, 0), vec3(0, 0, 1));
    uint32_t car = add_box(w, vec3(-8, 0.8f, 0), vec3(1, 0.25f, 0.5f), 4);
    opx_body_set_2d(w, car);
    for (int i = 0; i < 2; i++) {
        Vec3 at = vec3(i ? -7.2f : -8.8f, 0.4f, 0);
        uint32_t wheel = add_ball(w, at, 0.4f, 1);
        w->bodies[wheel].friction = 1;
        opx_body_set_2d(w, wheel);
        opx_joint_set_motor(w, opx_joint_hinge(w, car, wheel, at, vec3(0, 0, 1)), -10, 40);
    }
    float lowest = 0;
    int i = 0;
    for (; i < 900 && w->bodies[car].position.x < 14; i++) {
        steps(w, 1);
        lowest = fminf(lowest, w->bodies[car].position.y);
        CHECK(fabsf(w->bodies[car].position.z) < 1e-5f);
    }
    CHECK(w->bodies[car].position.x >= 14 && w->bodies[car].position.y > 0.3f && lowest > -2);
    free_world(w);
}

static void test_bodies_collide(void) {
    OPXPhysicsWorld* w = new_world();
    w->gravity = vec3_zero();
    uint32_t a = add_box(w, vec3_zero(), vec3(1, 1, 1), 1), b = add_box(w, vec3(1, 0, 0), vec3(1, 1, 1), 1);
    uint32_t j = opx_joint_rope(w, a, b, vec3_zero(), vec3(9, 0, 0));
    steps(w, 30);
    CHECK(near(w->bodies[b].position.x, 1, 1e-4f));             // overlapping, and left alone
    opx_joint_get(w, j)->bodiesCollide = true;
    opx_joint_set_limits(w, j, 0, 12);                           // slack, so that they can part
    steps(w, 60);
    CHECK(w->bodies[b].position.x - w->bodies[a].position.x > 1.9f);
    w->bodies[a].position.x = NAN;                              // does not spread through the joint
    steps(w, 10);
    CHECK(isfinite(w->bodies[b].position.x));
    free_world(w);
}

int main(void) {
    test_storage();
    test_pendulum();
    test_chain();
    test_heavy_chain();
    test_tangles();
    test_hinge();
    test_slider();
    test_weld_and_break();
    test_ropes_and_springs();
    test_car_and_bridge();
    test_bodies_collide();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
