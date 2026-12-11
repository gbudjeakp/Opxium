// Lesson 12: Functions as values (callbacks)
//
// In C you can pass a FUNCTION to another function. The receiver calls it later.
// That is how the engine calls your game code: you hand it game_update, it calls it
// every frame. The same idea drives the ECS "systems".

#include <stdio.h>
#include <stdlib.h>
#include "opxium/opxium.h"

// A function pointer type. "A pointer to a function that takes an int and returns an int."
typedef int (*IntFn)(int);

static int double_it(int n) { return n * 2; }
static int square_it(int n) { return n * n; }
static int negate_it(int n) { return -n; }

// This function does not know WHAT to do to the number: the caller decides.
static void apply_to_all(int* values, int count, IntFn fn) {
    for (int i = 0; i < count; i++) values[i] = fn(values[i]);
}

// Callbacks are how sorting works: you say how to compare, qsort does the rest.
static int by_value_descending(const void* a, const void* b) {
    int x = *(const int*)a, y = *(const int*)b;
    return y - x;
}

// ---- A tiny ECS: entities with data, and a system that acts on them -------------------

typedef struct { float x, y; } Position;
typedef struct { float dx, dy; } Velocity;

static OPXComponentID POSITION, VELOCITY;

// A system: called once for every entity that has all the components it asked for.
static void move_system(OPXWorld* world, OPXEntity entity, float dt, void* userData) {
    Position* p = opx_component_get(world, entity, POSITION);
    Velocity* v = opx_component_get(world, entity, VELOCITY);
    p->x += v->dx * dt;
    p->y += v->dy * dt;
    (*(int*)userData)++;                // userData: whatever you gave when registering
}

int main(void) {
    int numbers[4] = {1, 2, 3, 4};
    apply_to_all(numbers, 4, double_it);
    printf("doubled: %d %d %d %d\n", numbers[0], numbers[1], numbers[2], numbers[3]);
    apply_to_all(numbers, 4, square_it);
    printf("squared: %d %d %d %d\n", numbers[0], numbers[1], numbers[2], numbers[3]);

    // Store functions in an array and pick one by number:
    IntFn actions[3] = {double_it, square_it, negate_it};
    printf("action 2 on 9 gives %d\n", actions[2](9));

    int scores[5] = {30, 90, 10, 70, 50};
    qsort(scores, 5, sizeof(int), by_value_descending);
    printf("sorted: %d %d %d %d %d\n", scores[0], scores[1], scores[2], scores[3], scores[4]);

    // Now the engine's own callback mechanism, with no window needed.
    static OPXWorld world;
    opx_world_init(&world);
    POSITION = opx_component_register(&world, sizeof(Position));
    VELOCITY = opx_component_register(&world, sizeof(Velocity));

    for (int i = 0; i < 3; i++) {
        OPXEntity e = opx_entity_create(&world);
        Position* p = opx_component_add(&world, e, POSITION);
        p->x = 0.0f; p->y = (float)i;
        if (i < 2) {                    // the third entity has a position but no velocity
            Velocity* v = opx_component_add(&world, e, VELOCITY);
            v->dx = 10.0f; v->dy = 0.0f;
        }
    }

    int visited = 0;
    opx_system_add(&world, OPX_PHASE_UPDATE, opx_mask(POSITION, VELOCITY, -1, -1, -1, -1, -1, -1),
                   move_system, &visited);

    // The engine does this once per frame. Ten frames of a tenth of a second:
    for (int frame = 0; frame < 10; frame++) opx_world_run_systems(&world, OPX_PHASE_UPDATE, 0.1f);
    printf("the system ran %d times (2 entities x 10 frames)\n", visited);

    for (uint32_t e = 0; e < 3; e++) {
        Position* p = opx_component_get(&world, e, POSITION);
        printf("entity %u is at (%.1f, %.1f)\n", e, p->x, p->y);
    }
    opx_world_destroy(&world);

    return 0;
}

// Your turn:
//   1. Add  static int add_ten(int n)  and apply it.
//   2. Sort ascending instead of descending (change one line).
//   3. Give the third entity a Velocity too and see how "visited" changes.
