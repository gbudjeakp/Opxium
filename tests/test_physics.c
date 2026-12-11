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
    free(w);
}

static void test_limits(void) {
    OPXPhysicsWorld* w = new_world();
    for (int i = 0; i < OPX_MAX_BODIES; i++) CHECK(opx_body_create(w, vec3_zero(), 1.0f) == (uint32_t)i);
    CHECK(opx_body_create(w, vec3_zero(), 1.0f) == UINT32_MAX);

    for (int i = 0; i < OPX_MAX_COLLIDERS; i++) CHECK(opx_collider_add_sphere(w, 0, 1.0f) == (uint32_t)i);
    CHECK(opx_collider_add_aabb(w, 0, vec3(1, 1, 1)) == UINT32_MAX);
    CHECK(opx_collider_add_sphere(w, 0, 1.0f) == UINT32_MAX);
    free(w);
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
    free(w);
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
    free(w);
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
    free(w);
}

int main(void) {
    test_bodies();
    test_limits();
    test_overlap_functions();
    test_falling_and_landing();
    test_triggers_and_callbacks();
    test_two_dynamic_bodies();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
