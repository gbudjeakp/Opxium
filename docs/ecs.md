---
title: ECS
nav_order: 10
---

# Entity Component System

[ecs.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/ecs.h) provides a sparse-set ECS. The world is `engine->ecs`. The engine creates it and **runs your registered systems every frame**: once per frame in the update phase, and at the fixed timestep in the fixed-update phase.

## Model

- **Entity:** a `uint32_t` index. `OPX_MAX_ENTITIES` is 4096; freed indices are reused.
- **Component:** any plain struct. Register its size once to get an `OPXComponentID` (up to 64 types).
- **System:** a function the engine calls for every entity that has a given set of components.
- **Storage:** one packed array per component type plus sparse and dense index tables, so add, get and remove are O(1) and iteration over a type is cache friendly.
- **Mask:** each entity has a 64-bit mask of the components it owns.

## Usage

```c
typedef struct { float x, y; } Position;
typedef struct { float dx, dy; } Velocity;

static OPXComponentID POS, VEL;

// Runs once for each entity that has both Position and Velocity
static void move_system(OPXWorld* w, OPXEntity e, float dt, void* user) {
    Position* p = opx_component_get(w, e, POS);
    Velocity* v = opx_component_get(w, e, VEL);
    p->x += v->dx * dt;
    p->y += v->dy * dt;
}

void game_setup(OpxiumEngine* engine) {
    POS = opx_component_register(&engine->ecs, sizeof(Position));
    VEL = opx_component_register(&engine->ecs, sizeof(Velocity));

    opx_system_add(&engine->ecs, OPX_PHASE_FIXED_UPDATE,
                   opx_mask(POS, VEL, -1, -1, -1, -1, -1, -1), move_system, NULL);

    OPXEntity e = opx_entity_create(&engine->ecs);
    Position* p = opx_component_add(&engine->ecs, e, POS);   // zero-initialized
    p->x = 10;
    Velocity* v = opx_component_add(&engine->ecs, e, VEL);
    v->dx = 3;
}
```

That is all the wiring needed; `opxium_engine_run` calls the system. `examples/demo/scripts/demo.c` does exactly this for a character that follows an A* path.

## Systems

```c
int  opx_system_add(world, phase, componentMask, fn, userData);  // returns id, -1 if full
void opx_system_set_enabled(world, id, enabled);
```

| Phase | When it runs |
|-------|--------------|
| `OPX_PHASE_UPDATE` | Once per frame with the real frame time, after the update callback |
| `OPX_PHASE_FIXED_UPDATE` | Zero or more times per frame at `config.fixedTimestep`, after the fixed-update callback and before physics |

Use the fixed phase for movement, AI and anything that must not depend on frame rate; use the update phase for animation and presentation. Systems in the same phase run in registration order, up to `OPX_MAX_SYSTEMS` (64). A mask of `0` matches every alive entity.

Per frame the loop is: input, update callback, update-phase systems, then for each fixed step: fixed-update callback, fixed-phase systems, physics. Then drawing.

Systems may create components, remove components and destroy entities while running. Each entity is re-checked as iteration reaches it, so a destroyed entity is skipped.

## Iterating by hand

For one-off queries outside the frame loop, `opx_world_each` visits matching entities and can stop early:

```c
static bool count(OPXWorld* w, OPXEntity e, void* user) { (*(int*)user)++; return true; }
int n = 0;
opx_world_each(&engine->ecs, opx_mask(POS, -1, -1, -1, -1, -1, -1, -1), count, &n);
```

## Cautions

- Component pointers are invalidated when another component of the same type is removed (the last element is swapped in).
- `opx_component_get` returns `NULL` when the entity lacks the component.
- Systems and `opx_world_each` scan all 4096 entity slots; fine for now, not for large worlds.
- Pools allocate `4096 * componentSize` bytes per registered type, so keep components small.
- Components must be registered before use; register order is your component id.
