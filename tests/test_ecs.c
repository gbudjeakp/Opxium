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

static uint64_t mask_of(int a, int b) { return opx_mask(a, b, -1, -1, -1, -1, -1, -1); }

static bool count_visit(OPXWorld* w, OPXEntity e, void* user) {
    (void)w; (void)e;
    (*(int*)user)++;
    return true;
}

static void test_pointers_stay_put(void) {
    opx_world_init(&world);
    POS = opx_component_register(&world, sizeof(Position));
    OPXEntity first = opx_entity_create(&world), kept = opx_entity_create(&world);
    opx_component_add(&world, first, POS);
    Position* p = opx_component_add(&world, kept, POS);
    p->x = 42.0f;

    // Neither growing far past one page nor removing the others moves it
    for (int i = 0; i < 20000; i++) opx_component_add(&world, opx_entity_create(&world), POS);
    CHECK(opx_component_count(&world, POS) == 20002);
    CHECK(opx_component_get(&world, kept, POS) == p && p->x == 42.0f);
    for (OPXEntity e = 0; e < 20002; e++) if (e != kept) opx_entity_destroy(&world, e);
    CHECK(opx_component_get(&world, kept, POS) == p && p->x == 42.0f);
    CHECK(opx_component_count(&world, POS) == 1 && world.entityCount == 1);

    // The room is used again, and a new component never shows what was there before
    uint32_t pages = world.pools[POS].pageCount;
    for (int i = 0; i < 20000; i++) {
        Position* fresh = opx_component_add(&world, opx_entity_create(&world), POS);
        CHECK(fresh && fresh->x == 0.0f);
        fresh->x = 1.0f;
    }
    CHECK(world.pools[POS].pageCount == pages && world.entityLimit == 20002);
    opx_world_destroy(&world);
}

static void test_misuse_is_safe(void) {
    opx_world_init(&world);
    OPXEntity e = opx_entity_create(&world);
    CHECK(opx_component_add(&world, e, 3) == NULL);          // never registered: an error, not a crash
    CHECK(opx_component_get(&world, e, 3) == NULL);
    CHECK(!opx_component_has(&world, 999999, 0) && !opx_entity_alive(&world, 999999));
    CHECK(opx_entity_birth(&world, 999999) == 0);
    opx_entity_destroy(&world, OPX_INVALID_ENTITY);
    opx_component_remove(&world, OPX_INVALID_ENTITY, 0);
    CHECK(world.entityCount == 1);

    OPXComponentID tag = opx_component_register(&world, 0);  // a tag has no data
    CHECK(opx_component_add(&world, 12345, tag) == NULL);    // not alive
    CHECK(opx_component_add(&world, e, tag) != NULL && opx_component_count(&world, tag) == 1);
    OPXComponentID pos = opx_component_register(&world, sizeof(Position));
    Position* p = opx_component_ensure(&world, e, pos);
    CHECK(p && opx_component_ensure(&world, e, pos) == p);

    while (world.nextComponentID < OPX_MAX_COMPONENTS) opx_component_register(&world, 4);
    CHECK(opx_component_register(&world, 4) == OPX_INVALID_COMPONENT);
    CHECK(opx_component_count(&world, OPX_INVALID_COMPONENT) == 0);

    uint64_t birth = opx_entity_birth(&world, e);
    opx_entity_destroy(&world, e);
    CHECK(opx_entity_create(&world) == e && opx_entity_birth(&world, e) != birth);   // same id, someone else
    opx_world_destroy(&world);
}

// Visits only the owners of the rarest component, however many entities there are
static void test_walks_the_rarest(void) {
    opx_world_init(&world);
    POS = opx_component_register(&world, sizeof(Position));
    VEL = opx_component_register(&world, sizeof(Velocity));
    for (int i = 0; i < 50000; i++) {
        OPXEntity e = opx_entity_create(&world);
        opx_component_add(&world, e, POS);
        if (i % 10000 == 0) opx_component_add(&world, e, VEL);
    }
    int visits = 0;
    opx_world_each(&world, mask_of(POS, VEL), count_visit, &visits);
    CHECK(visits == 5);
    visits = 0;
    opx_world_each(&world, mask_of(POS, 40), count_visit, &visits);   // 40 does not exist
    CHECK(visits == 0);
    opx_world_each(&world, 0, count_visit, &visits);
    CHECK(visits == 50000);
    opx_world_destroy(&world);
}

// Every callback changes the world at random. No entity may be visited twice or after it was
// destroyed, none that was there all along may be missed, and new ones wait for the next walk.
typedef struct { uint8_t visited[4096]; uint64_t lastBirth; unsigned seed; int depth; } Churn;

static unsigned next_random(unsigned* seed) {
    *seed = *seed * 1664525u + 1013904223u;
    return *seed >> 16;
}

static bool churn_visit(OPXWorld* w, OPXEntity e, void* user) {
    Churn* c = user;
    CHECK(opx_entity_alive(w, e) && opx_component_has(w, e, POS));
    CHECK(opx_entity_birth(w, e) <= c->lastBirth);
    CHECK(e < 4096 && !c->visited[e]);
    if (e < 4096) c->visited[e] = 1;

    OPXEntity other = next_random(&c->seed) % w->entityLimit;
    switch (next_random(&c->seed) % 6) {
        case 0: opx_entity_destroy(w, e); break;
        case 1: opx_entity_destroy(w, other); break;
        case 2: opx_component_remove(w, other, POS); break;
        case 3: if (w->entityCount < 2000) opx_component_add(w, opx_entity_create(w), POS); break;
        case 4: if (w->entityCount < 2000) opx_component_add(w, opx_entity_create(w), POS); break;
        default:
            if (c->depth == 0 && next_random(&c->seed) % 50 == 0) {   // a walk inside a walk
                Churn* inner = calloc(1, sizeof(Churn));
                inner->lastBirth = w->births;
                inner->seed = next_random(&c->seed);
                inner->depth = 1;
                opx_world_each(w, mask_of(POS, -1), churn_visit, inner);
                free(inner);
            }
            break;
    }
    return true;
}

static void test_changes_during_a_walk(void) {
    opx_world_init(&world);
    POS = opx_component_register(&world, sizeof(Position));
    for (int i = 0; i < 1000; i++) opx_component_add(&world, opx_entity_create(&world), POS);
    Churn* c = malloc(sizeof(Churn));
    unsigned seed = 7;
    for (int round = 0; round < 200; round++) {
        memset(c, 0, sizeof(*c));
        c->lastBirth = world.births;
        c->seed = seed += 101;
        opx_world_each(&world, mask_of(POS, -1), churn_visit, c);

        // Afterwards the lists are complete and agree with each other
        CHECK(world.entities.holes == 0 && world.entities.count == world.entityCount);
        uint32_t owners = 0;
        for (OPXEntity e = 0; e < world.entityLimit; e++) owners += opx_component_has(&world, e, POS);
        CHECK(owners == opx_component_count(&world, POS));
        int visits = 0;
        opx_world_each(&world, mask_of(POS, -1), count_visit, &visits);
        CHECK(visits == (int)owners);
        while (world.entityCount < 500) opx_component_add(&world, opx_entity_create(&world), POS);
    }
    free(c);
    opx_world_destroy(&world);
}

int main(void) {
    test_components();
    test_systems_run_on_matching_entities();
    test_order_mask_zero_and_limits();
    test_destroy_during_iteration();
    test_pointers_stay_put();
    test_misuse_is_safe();
    test_walks_the_rarest();
    test_changes_during_a_walk();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
