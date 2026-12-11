// Unit tests for the ECS and its registered systems
#include "opxium/ecs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

typedef struct { float x, y; } Position;
typedef struct { float dx, dy; } Velocity;

static OPXWorld world;
static OPXComponentID POS, VEL;

static void move_system(OPXWorld* w, OPXEntity e, float dt, void* user) {
    Position* p = opx_component_get(w, e, POS);
    Velocity* v = opx_component_get(w, e, VEL);
    p->x += v->dx * dt;
    p->y += v->dy * dt;
    (*(int*)user)++;
}

static void count_system(OPXWorld* w, OPXEntity e, float dt, void* user) {
    (void)w; (void)e; (void)dt;
    (*(int*)user)++;
}

static void order_system_a(OPXWorld* w, OPXEntity e, float dt, void* user) {
    (void)w; (void)e; (void)dt;
    char* log = user;
    strcat(log, "a");
}

static void order_system_b(OPXWorld* w, OPXEntity e, float dt, void* user) {
    (void)w; (void)e; (void)dt;
    char* log = user;
    strcat(log, "b");
}

static void destroy_next_system(OPXWorld* w, OPXEntity e, float dt, void* user) {
    (void)dt; (void)user;
    // Destroys the entity right after this one; the loop must skip it
    if (opx_entity_alive(w, e + 1)) opx_entity_destroy(w, e + 1);
}

static void test_components(void) {
    opx_world_init(&world);
    POS = opx_component_register(&world, sizeof(Position));
    VEL = opx_component_register(&world, sizeof(Velocity));

    OPXEntity a = opx_entity_create(&world);
    OPXEntity b = opx_entity_create(&world);
    Position* pa = opx_component_add(&world, a, POS);
    CHECK(pa != NULL && pa->x == 0.0f); // zero-initialised
    CHECK(opx_component_add(&world, a, POS) == NULL); // no duplicates
    opx_component_add(&world, b, POS);
    CHECK(opx_component_has(&world, a, POS) && !opx_component_has(&world, a, VEL));

    pa->x = 7.0f;
    opx_component_remove(&world, b, POS);
    CHECK(opx_component_get(&world, b, POS) == NULL);
    CHECK(((Position*)opx_component_get(&world, a, POS))->x == 7.0f);

    opx_entity_destroy(&world, a);
    CHECK(!opx_entity_alive(&world, a));
    opx_world_destroy(&world);
}

static void test_systems_run_on_matching_entities(void) {
    opx_world_init(&world);
    POS = opx_component_register(&world, sizeof(Position));
    VEL = opx_component_register(&world, sizeof(Velocity));

    OPXEntity mover = opx_entity_create(&world);
    opx_component_add(&world, mover, POS);
    Velocity* v = opx_component_add(&world, mover, VEL);
    v->dx = 2.0f;
    v->dy = -4.0f;

    OPXEntity still = opx_entity_create(&world); // has Position only, must not match
    opx_component_add(&world, still, POS);

    int calls = 0;
    int id = opx_system_add(&world, OPX_PHASE_UPDATE, opx_mask(POS, VEL, -1, -1, -1, -1, -1, -1),
                            move_system, &calls);
    CHECK(id == 0);

    opx_world_run_systems(&world, OPX_PHASE_UPDATE, 0.5f);
    Position* p = opx_component_get(&world, mover, POS);
    CHECK(calls == 1 && p->x == 1.0f && p->y == -2.0f);
    CHECK(((Position*)opx_component_get(&world, still, POS))->x == 0.0f);

    opx_world_run_systems(&world, OPX_PHASE_FIXED_UPDATE, 0.5f); // other phase: nothing runs
    CHECK(calls == 1);

    opx_system_set_enabled(&world, id, false);
    opx_world_run_systems(&world, OPX_PHASE_UPDATE, 0.5f);
    CHECK(calls == 1);
    opx_system_set_enabled(&world, id, true);
    opx_world_run_systems(&world, OPX_PHASE_UPDATE, 0.5f);
    CHECK(calls == 2);

    opx_world_destroy(&world);
}

static void test_order_mask_zero_and_limits(void) {
    opx_world_init(&world);
    opx_entity_create(&world);
    opx_entity_create(&world);

    char log[16] = "";
    opx_system_add(&world, OPX_PHASE_UPDATE, 0, order_system_a, log);
    opx_system_add(&world, OPX_PHASE_UPDATE, 0, order_system_b, log);
    opx_world_run_systems(&world, OPX_PHASE_UPDATE, 0.0f);
    CHECK(strcmp(log, "aabb") == 0); // registration order, mask 0 matches every entity

    CHECK(opx_system_add(&world, OPX_PHASE_UPDATE, 0, NULL, NULL) == -1);
    CHECK(opx_system_add(&world, OPX_PHASE_COUNT, 0, order_system_a, log) == -1);
    int extra = (int)world.systemCount;
    while (extra < OPX_MAX_SYSTEMS) { opx_system_add(&world, OPX_PHASE_UPDATE, 0, order_system_a, log); extra++; }
    CHECK(opx_system_add(&world, OPX_PHASE_UPDATE, 0, order_system_a, log) == -1); // table full
    opx_world_destroy(&world);
}

static void test_destroy_during_iteration(void) {
    opx_world_init(&world);
    OPXEntity first = opx_entity_create(&world);
    OPXEntity second = opx_entity_create(&world);
    (void)first;

    int visits = 0;
    opx_system_add(&world, OPX_PHASE_UPDATE, 0, destroy_next_system, NULL);
    opx_system_add(&world, OPX_PHASE_UPDATE, 0, count_system, &visits);
    opx_world_run_systems(&world, OPX_PHASE_UPDATE, 0.0f);

    CHECK(!opx_entity_alive(&world, second));
    CHECK(visits == 1); // the destroyed entity is not visited by later systems
    opx_world_destroy(&world);
}

int main(void) {
    test_components();
    test_systems_run_on_matching_entities();
    test_order_mask_zero_and_limits();
    test_destroy_during_iteration();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
