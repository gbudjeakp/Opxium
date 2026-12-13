// Unit tests for the 3D physics world: bodies, forces, collision tests and the step
#include "opxium/physics.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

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
    for (int i = 0; i < count; i++) opx_physics_step(w, 1.0f / 60.0f);
}

static uint32_t add_floor(OPXPhysicsWorld* w) {   // top at y = 0
    uint32_t floor = opx_body_create(w, vec3(0, -1, 0), 0.0f);
    opx_collider_add_aabb(w, floor, vec3(50, 1, 50));
    return floor;
}

static uint32_t add_crate(OPXPhysicsWorld* w, Vec3 position) {
    uint32_t body = opx_body_create(w, position, 1.0f);
    opx_collider_add_box(w, body, vec3(0.5f, 0.5f, 0.5f));
    return body;
}

static void test_bodies(void) {
    OPXPhysicsWorld* w = new_world();
    CHECK(w->bodyCount == 0 && near(w->gravity.y, OPX_GRAVITY, 1e-6f));

    uint32_t dyn = opx_body_create(w, vec3(1, 2, 3), 2.0f);
    uint32_t sta = opx_body_create(w, vec3(0, 0, 0), 0.0f);
    CHECK(dyn == 0 && sta == 1);
    CHECK(near(w->bodies[dyn].invMass, 0.5f, 1e-6f) && w->bodies[dyn].useGravity && !w->bodies[dyn].isStatic);
    CHECK(w->bodies[sta].isStatic && w->bodies[sta].invMass == 0.0f && !w->bodies[sta].useGravity);

    // Forces and impulses move dynamic bodies only
    opx_body_apply_impulse(w, dyn, vec3(4, 0, 0));          // velocity change = impulse / mass
    CHECK(near(w->bodies[dyn].velocity.x, 2.0f, 1e-6f));
    opx_body_apply_impulse(w, sta, vec3(4, 0, 0));
    CHECK(w->bodies[sta].velocity.x == 0.0f);
    opx_body_apply_force(w, dyn, vec3(0, 6, 0));
    opx_body_apply_force(w, dyn, vec3(0, 6, 0));            // forces accumulate
    CHECK(near(w->bodies[dyn].force.y, 12.0f, 1e-6f));
    opx_body_apply_force(w, sta, vec3(0, 6, 0));
    CHECK(w->bodies[sta].force.y == 0.0f);
    opx_body_apply_force(w, 999, vec3(1, 1, 1));            // an unknown id is ignored

    opx_body_destroy(w, dyn);
    CHECK(!w->bodies[dyn].active);
    opx_body_destroy(w, 999);                                // ignored too
    opx_physics_destroy(w);
    CHECK(w->bodyCount == 0);
    free_world(w);
}

static void test_storage(void) {
    OPXPhysicsWorld* w = new_world();
    for (uint32_t i = 0; i < 5000; i++) {
        CHECK(opx_body_create(w, vec3((float)i * 3, 0, 0), 1.0f) == i);
        CHECK(opx_collider_add_sphere(w, i, 1.0f) == i);
    }
    CHECK(w->bodyCount == 5000 && w->bodies[4999].position.x == 4999 * 3.0f);

    // Destroying a body takes its colliders along, and both ids are used again
    opx_collider_add_aabb(w, 7, vec3(1, 1, 1));
    opx_body_destroy(w, 7);
    CHECK(opx_body_get(w, 7) == NULL && !w->colliders[7].active && !w->colliders[5000].active);
    opx_body_destroy(w, 7);                                  // twice is harmless
    CHECK(opx_collider_add_sphere(w, 7, 1.0f) == OPX_INVALID_BODY);
    CHECK(opx_collider_add_sphere(w, 99999, 1.0f) == OPX_INVALID_BODY);
    CHECK(opx_body_create(w, vec3_zero(), 1.0f) == 7 && opx_body_create(w, vec3_zero(), 1.0f) == 5000);
    opx_collider_add_sphere(w, 7, 1.0f);
    opx_collider_add_aabb(w, 7, vec3(1, 1, 1));
    CHECK(w->colliderCount == 5001);

    // One collider of several
    uint32_t first = w->bodies[7].firstCollider, second = w->colliders[first].next;
    opx_collider_remove(w, second);
    CHECK(w->bodies[7].firstCollider == first && w->colliders[first].next == OPX_INVALID_BODY);
    opx_collider_remove(w, first);
    opx_collider_remove(w, first);
    CHECK(w->bodies[7].firstCollider == OPX_INVALID_BODY);
    free_world(w);
}

static void test_overlap_functions(void) {
    OPXContact c;

    // AABB vs AABB: unit boxes 1.5 apart on X overlap by 0.5, pushing along X
    CHECK(opx_aabb_vs_aabb(vec3(0, 0, 0), vec3(1, 1, 1), vec3(1.5f, 0, 0), vec3(1, 1, 1), &c));
    CHECK(near(c.depth, 0.5f, 1e-5f) && c.normal.x == 1.0f && c.normal.y == 0.0f);
    CHECK(opx_aabb_vs_aabb(vec3(0, 0, 0), vec3(1, 1, 1), vec3(-1.5f, 0, 0), vec3(1, 1, 1), &c));
    CHECK(c.normal.x == -1.0f);                              // the normal points from A to B
    CHECK(opx_aabb_vs_aabb(vec3(0, 0, 0), vec3(1, 1, 1), vec3(0, 1.8f, 0), vec3(1, 1, 1), &c));
    CHECK(c.normal.y == 1.0f && near(c.depth, 0.2f, 1e-5f)); // least penetration wins
    CHECK(!opx_aabb_vs_aabb(vec3(0, 0, 0), vec3(1, 1, 1), vec3(2, 0, 0), vec3(1, 1, 1), NULL));  // touching: no hit
    CHECK(!opx_aabb_vs_aabb(vec3(0, 0, 0), vec3(1, 1, 1), vec3(5, 0, 0), vec3(1, 1, 1), NULL));
    CHECK(opx_aabb_vs_aabb(vec3(0, 0, 0), vec3(1, 1, 1), vec3(1, 0, 0), vec3(1, 1, 1), NULL));   // NULL contact is fine

    // Sphere vs sphere
    CHECK(opx_sphere_vs_sphere(vec3(0, 0, 0), 1.0f, vec3(1.5f, 0, 0), 1.0f, &c));
    CHECK(near(c.depth, 0.5f, 1e-5f) && near(c.normal.x, 1.0f, 1e-5f));
    CHECK(!opx_sphere_vs_sphere(vec3(0, 0, 0), 1.0f, vec3(2, 0, 0), 1.0f, NULL));
    CHECK(opx_sphere_vs_sphere(vec3(1, 1, 1), 1.0f, vec3(1, 1, 1), 1.0f, &c));
    CHECK(c.normal.y == 1.0f);                               // identical centres: a defined direction, not NaN

    // AABB vs sphere
    CHECK(opx_aabb_vs_sphere(vec3(0, 0, 0), vec3(1, 1, 1), vec3(1.5f, 0, 0), 1.0f, &c));
    CHECK(near(c.depth, 0.5f, 1e-5f) && near(c.normal.x, 1.0f, 1e-5f));
    CHECK(!opx_aabb_vs_sphere(vec3(0, 0, 0), vec3(1, 1, 1), vec3(3, 0, 0), 1.0f, NULL));
    CHECK(opx_aabb_vs_sphere(vec3(0, 0, 0), vec3(1, 1, 1), vec3(0, 0, 0), 0.5f, &c));    // centre inside the box
}

static void test_falling_and_landing(void) {
    OPXPhysicsWorld* w = new_world();
    uint32_t floor = opx_body_create(w, vec3(0, -1, 0), 0.0f);       // top face at y = 0
    opx_collider_add_aabb(w, floor, vec3(10, 1, 10));
    uint32_t ball = opx_body_create(w, vec3(0, 3, 0), 1.0f);
    opx_collider_add_sphere(w, ball, 0.5f);

    float startY = w->bodies[ball].position.y;
    for (int i = 0; i < 20; i++) opx_physics_step(w, 1.0f / 60.0f);
    CHECK(w->bodies[ball].position.y < startY);              // gravity pulls it down
    CHECK(w->bodies[ball].velocity.y < 0.0f);

    for (int i = 0; i < 600; i++) opx_physics_step(w, 1.0f / 60.0f);
    CHECK(w->bodies[ball].position.y > 0.3f);                // it did not fall through the floor
    CHECK(w->bodies[ball].position.y < 0.7f);                // and it settled on top of it
    CHECK(fabsf(w->bodies[ball].velocity.y) < 0.5f);
    CHECK(w->bodies[floor].position.y == -1.0f);             // static bodies never move
    free_world(w);
}

typedef struct { int hits; uint32_t a, b; } HitLog;

static void log_hit(OPXContact* c, void* user) {
    HitLog* log = user;
    log->hits++;
    log->a = c->bodyA;
    log->b = c->bodyB;
}

static void test_triggers_and_callbacks(void) {
    OPXPhysicsWorld* w = new_world();
    HitLog log = {0};
    w->onCollision = log_hit;
    w->collisionUserData = &log;

    uint32_t zone = opx_body_create(w, vec3(0, 0, 0), 0.0f);
    uint32_t zoneCollider = opx_collider_add_aabb(w, zone, vec3(2, 2, 2));
    w->colliders[zoneCollider].isTrigger = true;
    uint32_t ball = opx_body_create(w, vec3(0, 0, 0), 1.0f);
    w->bodies[ball].useGravity = false;
    opx_collider_add_sphere(w, ball, 0.5f);

    opx_physics_step(w, 1.0f / 60.0f);
    CHECK(log.hits == 1 && log.a == zone && log.b == ball);                 // reported...
    CHECK(near(w->bodies[ball].position.x, 0.0f, 1e-6f) &&
          near(w->bodies[ball].position.y, 0.0f, 1e-6f));                    // ...but nothing was pushed

    // A destroyed body stops colliding
    opx_body_destroy(w, ball);
    log.hits = 0;
    opx_physics_step(w, 1.0f / 60.0f);
    CHECK(log.hits == 0);

    // Two static bodies never collide with each other
    uint32_t s2 = opx_body_create(w, vec3(0, 0, 0), 0.0f);
    opx_collider_add_aabb(w, s2, vec3(1, 1, 1));
    opx_physics_step(w, 1.0f / 60.0f);
    CHECK(log.hits == 0);
    free_world(w);
}

static void test_two_dynamic_bodies(void) {
    OPXPhysicsWorld* w = new_world();
    w->gravity = vec3_zero();
    uint32_t a = opx_body_create(w, vec3(0, 0, 0), 1.0f);
    uint32_t b = opx_body_create(w, vec3(1.5f, 0, 0), 1.0f);
    opx_collider_add_sphere(w, a, 1.0f);
    opx_collider_add_sphere(w, b, 1.0f);
    opx_body_apply_impulse(w, a, vec3(5, 0, 0));
    for (int i = 0; i < 30; i++) opx_physics_step(w, 1.0f / 60.0f);
    CHECK(w->bodies[b].velocity.x > 0.0f);                   // the push was passed on
    CHECK(w->bodies[b].position.x - w->bodies[a].position.x > 1.5f);   // and they separated
    free_world(w);
}

static void test_offset(void) {
    OPXPhysicsWorld* w = new_world();
    add_floor(w);
    uint32_t body = opx_body_create(w, vec3(0, 3, 0), 1.0f);
    uint32_t c = opx_collider_add_aabb(w, body, vec3(0.5f, 0.5f, 0.5f));
    w->colliders[c].offset = vec3(0, 1, 0);                  // the shape sits above the body
    steps(w, 600);
    CHECK(near(w->bodies[body].position.y, -0.5f, 0.05f));   // so the body ends up below the floor

    // Two colliders of one body leave each other alone
    uint32_t pair = opx_body_create(w, vec3(20, 5, 0), 1.0f);
    w->bodies[pair].useGravity = false;
    opx_collider_add_sphere(w, pair, 1.0f);
    opx_collider_add_sphere(w, pair, 1.0f);
    steps(w, 30);
    CHECK(near(w->bodies[pair].position.x, 20.0f, 1e-6f) && near(w->bodies[pair].position.y, 5.0f, 1e-6f));
    free_world(w);
}

// The sphere comes first here, so the solver sees the pair the other way around
static void test_order_does_not_matter(void) {
    OPXPhysicsWorld* w = new_world();
    uint32_t ball = opx_body_create(w, vec3(0, 2, 0), 1.0f);
    opx_collider_add_sphere(w, ball, 0.5f);
    add_floor(w);
    steps(w, 300);
    CHECK(near(w->bodies[ball].position.y, 0.5f, 0.05f));
    free_world(w);
}

static void test_friction(void) {
    float went[2];
    for (int icy = 0; icy < 2; icy++) {
        OPXPhysicsWorld* w = new_world();
        add_floor(w);
        uint32_t crate = add_crate(w, vec3(0, 0.5f, 0));
        w->bodies[crate].linearDamping = 0.0f;
        if (icy) w->bodies[crate].friction = 0.0f;
        w->bodies[crate].velocity.x = 4.0f;
        steps(w, 120);
        went[icy] = w->bodies[crate].position.x;
        CHECK(icy ? near(w->bodies[crate].velocity.x, 4.0f, 0.05f) : near(w->bodies[crate].velocity.x, 0.0f, 0.05f));
        free_world(w);
    }
    // Wood stops after v^2 / (2 * friction * g); ice does not stop at all. The floor's friction is
    // 0.5 as well, and the two are averaged by multiplying and taking the square root.
    CHECK(near(went[0], 16.0f / (2 * 0.5f * 9.81f), 0.25f));
    CHECK(near(went[1], 8.0f, 0.1f));
}

static void test_turning(void) {
    OPXPhysicsWorld* w = new_world();
    add_floor(w);

    // A ball that is pushed starts to roll, and without drag it rolls without slipping
    uint32_t ball = opx_body_create(w, vec3(0, 0.5f, 20), 1.0f);
    opx_collider_add_sphere(w, ball, 0.5f);
    w->bodies[ball].linearDamping = w->bodies[ball].angularDamping = 0.0f;
    w->bodies[ball].velocity.x = 3.5f;
    steps(w, 120);
    CHECK(near(w->bodies[ball].velocity.x, 2.5f, 0.1f));     // 5/7 of it stays speed, the rest is spin
    CHECK(near(w->bodies[ball].angularVel.z, -w->bodies[ball].velocity.x / 0.5f, 0.1f));

    // A crate with its middle over the edge of a ledge tips over and ends up flat on a side
    uint32_t ledge = opx_body_create(w, vec3(-2, 1, 0), 0.0f);
    opx_collider_add_aabb(w, ledge, vec3(2, 1, 5));          // ends at x = 0, top at y = 2
    uint32_t crate = add_crate(w, vec3(0.2f, 2.5f, 0));
    float turned = 0.0f;
    for (int i = 0; i < 600; i++) {
        opx_physics_step(w, 1.0f / 60.0f);
        turned = fmaxf(turned, fabsf(w->bodies[crate].rotation.z));
    }
    CHECK(turned > 0.2f);
    CHECK(near(w->bodies[crate].position.y, 0.5f, 0.03f) && vec3_len(w->bodies[crate].velocity) < 0.02f);

    // An axis-aligned box in the same spot never turns
    uint32_t straight = opx_body_create(w, vec3(0.2f, 2.5f, 3), 1.0f);
    opx_collider_add_aabb(w, straight, vec3(0.5f, 0.5f, 0.5f));
    steps(w, 120);
    CHECK(w->bodies[straight].rotation.w == 1.0f && near(w->bodies[straight].position.y, 2.5f, 0.03f));

    // Pushed off centre it spins, pushed through the centre it does not
    uint32_t a = add_crate(w, vec3(0, 50, 0)), b = add_crate(w, vec3(5, 50, 0));
    opx_body_apply_impulse_at(w, a, vec3(1, 0, 0), vec3(0, 50.5f, 0));
    opx_body_apply_impulse_at(w, b, vec3(1, 0, 0), vec3(5, 50, 0));
    CHECK(near(w->bodies[a].angularVel.z, -3.0f, 1e-3f));    // 0.5 arm / (1/6) inertia
    CHECK(near(w->bodies[a].velocity.x, 1.0f, 1e-5f) && near(w->bodies[b].angularVel.z, 0.0f, 1e-5f));
    opx_body_apply_torque(w, b, vec3(0, 10, 0));
    steps(w, 1);
    CHECK(near(w->bodies[b].angularVel.y, 10.0f * 6 / 60 * 0.95f, 1e-3f));
    free_world(w);
}

static void test_stack(void) {
    OPXPhysicsWorld* w = new_world();
    add_floor(w);
    uint32_t crates[10];
    for (int i = 0; i < 10; i++) crates[i] = add_crate(w, vec3(0, 0.5f + (float)i, 0));
    steps(w, 1200);   // twenty seconds
    for (int i = 0; i < 10; i++) {
        Vec3 p = w->bodies[crates[i]].position;
        CHECK(near(p.x, 0.0f, 0.2f) && near(p.z, 0.0f, 0.2f) && near(p.y, 0.5f + (float)i, 0.1f));
    }
    free_world(w);
}

static void test_2d(void) {
    OPXPhysicsWorld* w = new_world();
    add_floor(w);
    uint32_t ids[12];
    for (int i = 0; i < 12; i++) {
        ids[i] = add_crate(w, vec3((float)(i % 3) * 0.7f, 1.0f + (float)i, (float)(i % 2) * 0.1f));
        opx_body_set_2d(w, ids[i]);
    }
    opx_body_apply_impulse(w, ids[0], vec3(0, 0, 9));        // ignored: locked
    steps(w, 600);
    for (int i = 0; i < 12; i++) {
        const OPXRigidBody* b = &w->bodies[ids[i]];
        CHECK(near(b->position.z, (float)(i % 2) * 0.1f, 1e-6f));
        CHECK(near(b->rotation.x, 0.0f, 1e-5f) && near(b->rotation.y, 0.0f, 1e-5f));
        CHECK(b->position.y > 0.4f);
    }
    free_world(w);
}

static void test_raycast(void) {
    OPXPhysicsWorld* w = new_world();
    OPXPhysicsHit hit;
    CHECK(!opx_physics_raycast(w, vec3_zero(), vec3(1, 0, 0), OPX_INVALID_BODY, &hit));   // an empty world

    uint32_t floor = add_floor(w);
    uint32_t ball = opx_body_create(w, vec3(0, 3, 0), 1.0f);
    uint32_t ballCollider = opx_collider_add_sphere(w, ball, 1.0f);
    uint32_t crate = add_crate(w, vec3(5, 3, 0));

    CHECK(opx_physics_raycast(w, vec3(-5, 3, 0), vec3(15, 3, 0), OPX_INVALID_BODY, &hit));
    CHECK(hit.body == ball && hit.collider == ballCollider && near(hit.distance, 4.0f, 1e-4f));
    CHECK(near(hit.point.x, -1.0f, 1e-4f) && near(hit.normal.x, -1.0f, 1e-4f));
    CHECK(opx_physics_raycast(w, vec3(-5, 3, 0), vec3(15, 3, 0), ball, &hit));
    CHECK(hit.body == crate && near(hit.distance, 9.5f, 1e-4f) && hit.normal.x == -1.0f);
    CHECK(opx_physics_raycast(w, vec3(0, 10, 9), vec3(0, -10, 9), OPX_INVALID_BODY, &hit));
    CHECK(hit.body == floor && near(hit.point.y, 0.0f, 1e-4f) && hit.normal.y == 1.0f);
    CHECK(!opx_physics_raycast(w, vec3(0, 10, 9), vec3(0, 1, 9), OPX_INVALID_BODY, NULL));      // too short
    CHECK(opx_physics_raycast(w, vec3(0, 3, 0), vec3(9, 3, 0), OPX_INVALID_BODY, &hit));        // from inside
    CHECK(hit.body == ball && hit.distance == 0.0f);

    // A turned crate is hit on its corner, and a moved one where it is now
    opx_body_move(w, crate, vec3(5, 8, 0), quat_axis_angle(vec3(0, 0, 1), 0.785398f));
    CHECK(!opx_physics_raycast(w, vec3(2, 3, 0), vec3(15, 3, 0), OPX_INVALID_BODY, &hit));
    CHECK(opx_physics_raycast(w, vec3(0, 8.01f, 0), vec3(15, 8.01f, 0), OPX_INVALID_BODY, &hit));
    CHECK(hit.body == crate && near(hit.point.x, 5 - 0.7071f, 0.02f));
    CHECK(near(hit.normal.x, -0.7071f, 1e-3f) && near(hit.normal.y, 0.7071f, 1e-3f));

    w->colliders[ballCollider].isTrigger = true;
    CHECK(!opx_physics_raycast(w, vec3(-5, 3, 0), vec3(15, 3, 0), OPX_INVALID_BODY, &hit));
    free_world(w);
}

// The tree must find exactly what looking at every pair finds
typedef struct { uint32_t count; uint64_t sum; } PairLog;

static void log_pair(OPXContact* c, void* user) {
    PairLog* log = user;
    log->count++;
    log->sum += (uint64_t)c->colliderA * 1000003u + c->colliderB;
}

static float random_between(unsigned* seed, float lo, float hi) {
    *seed = *seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(*seed >> 16) / 65535.0f;
}

static void test_finds_every_pair(void) {
    unsigned seed = 3;
    for (int round = 0; round < 20; round++) {
        OPXPhysicsWorld* w = new_world();
        w->gravity = vec3_zero();
        for (uint32_t i = 0; i < 300; i++) {
            Vec3 at = vec3(random_between(&seed, -8, 8), random_between(&seed, -8, 8), random_between(&seed, -8, 8));
            if (round % 4 == 0) at = vec3(0, at.y, 0);       // a pole
            if (round % 4 == 1) at = vec3(1, 1, 1);          // all in one place
            uint32_t b = opx_body_create(w, at, i % 5 == 0 ? 0.0f : 1.0f);
            uint32_t c = opx_collider_add_sphere(w, b, random_between(&seed, 0.1f, i % 50 == 0 ? 6.0f : 1.0f));
            w->colliders[c].isTrigger = true;                // nothing is pushed
        }
        PairLog expected = {0}, found = {0};
        for (uint32_t i = 0; i < 300; i++)
            for (uint32_t j = i + 1; j < 300; j++)
                if (!(w->bodies[i].isStatic && w->bodies[j].isStatic) &&
                    opx_sphere_vs_sphere(w->bodies[i].position, w->colliders[i].sphere.radius,
                                         w->bodies[j].position, w->colliders[j].sphere.radius, NULL)) {
                    expected.count++;
                    expected.sum += (uint64_t)i * 1000003u + j;
                }
        w->onCollision = log_pair;
        w->collisionUserData = &found;
        opx_physics_step(w, 1.0f / 60.0f);
        CHECK(found.count == expected.count && found.sum == expected.sum);

        // Rays: the same nearest hit as trying every sphere on its own
        for (uint32_t i = 0; i < 300; i++) w->colliders[i].isTrigger = false;
        for (int ray = 0; ray < 50; ray++) {
            Vec3 from = vec3(random_between(&seed, -20, 20), 20, random_between(&seed, -20, 20));
            Vec3 to = vec3(random_between(&seed, -9, 9), -20, random_between(&seed, -9, 9));
            OPXPhysicsHit hit, one;
            bool any = opx_physics_raycast(w, from, to, OPX_INVALID_BODY, &hit);
            float best = INFINITY;
            OPXPhysicsWorld* single = new_world();
            opx_body_create(single, vec3_zero(), 0.0f);
            opx_collider_add_sphere(single, 0, 1.0f);
            for (uint32_t i = 0; i < 300; i++) {
                single->colliders[0].sphere.radius = w->colliders[i].sphere.radius;
                opx_body_move(single, 0, w->bodies[i].position, quat_identity());
                if (opx_physics_raycast(single, from, to, OPX_INVALID_BODY, &one)) best = fminf(best, one.distance);
            }
            free_world(single);
            CHECK(any == (best < INFINITY) && (!any || near(hit.distance, best, 1e-3f)));
        }
        free_world(w);
    }
}

// Creating and destroying things while contacts are reported
typedef struct { OPXPhysicsWorld* w; int hits; float speed; } Bullets;

static void explode(OPXContact* c, void* user) {
    Bullets* b = user;
    b->hits++;
    b->speed = fmaxf(b->speed, c->speed);
    CHECK(b->w->bodies[c->bodyA].active && b->w->bodies[c->bodyB].active);
    opx_body_destroy(b->w, c->bodyB);
    for (int i = 0; i < 40; i++) {
        uint32_t spark = opx_body_create(b->w, vec3((float)i * 3, 100, 0), 1.0f);
        opx_collider_add_sphere(b->w, spark, 0.1f);
    }
}

static void test_changes_in_callback(void) {
    OPXPhysicsWorld* w = new_world();
    Bullets bullets = {w, 0, 0.0f};
    add_floor(w);
    for (int i = 0; i < 20; i++) {
        uint32_t b = opx_body_create(w, vec3((float)i * 3 - 20, 0.2f, 0), 1.0f);
        opx_collider_add_sphere(w, b, 0.5f);
        opx_collider_add_sphere(w, b, 0.4f);                 // a second one, so there is more to report
        w->bodies[b].velocity.y = -10.0f;
    }
    w->onCollision = explode;
    w->collisionUserData = &bullets;
    opx_physics_step(w, 1.0f / 60.0f);
    CHECK(bullets.hits == 20 && near(bullets.speed, 10.0f, 0.5f));
    CHECK(opx_body_create(w, vec3_zero(), 1.0f) <= 20);      // the old ids are free again
    free_world(w);
}

static void test_broken_numbers(void) {
    OPXPhysicsWorld* w = new_world();
    add_floor(w);
    uint32_t crate = add_crate(w, vec3(0, 0.5f, 0));
    uint32_t lost = add_crate(w, vec3(0, 0.5f, 0));
    w->bodies[lost].position.x = NAN;
    uint32_t empty = opx_body_create(w, vec3(3, 3, 3), 1.0f);
    opx_collider_add_box(w, empty, vec3_zero());             // no size at all
    steps(w, 60);
    CHECK(near(w->bodies[crate].position.y, 0.5f, 0.05f));   // one broken body does not spread
    CHECK(!isnan(w->bodies[empty].position.y));
    opx_physics_step(w, 0.0f);
    opx_physics_step(w, NAN);
    free_world(w);
}

int main(void) {
    test_bodies();
    test_storage();
    test_overlap_functions();
    test_falling_and_landing();
    test_triggers_and_callbacks();
    test_two_dynamic_bodies();
    test_offset();
    test_order_does_not_matter();
    test_friction();
    test_turning();
    test_stack();
    test_2d();
    test_raycast();
    test_finds_every_pair();
    test_changes_in_callback();
    test_broken_numbers();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
