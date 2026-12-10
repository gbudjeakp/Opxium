---
title: ECS
nav_order: 10
---

# Entity Component System

[ecs.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/ecs.h) provides a sparse-set ECS. The world is `engine->ecs`, initialized by the engine, but the engine loop does not run any systems yet.

## Model

- **Entity:** a `uint32_t` index. `OPX_MAX_ENTITIES` is 4096; freed indices are reused.
- **Component:** any plain struct. Register its size once to get an `OPXComponentID` (up to 64 types).
- **Storage:** one packed array per component type plus sparse and dense index tables, so add, get and remove are O(1) and iteration over a type is cache friendly.
- **Mask:** each entity has a 64-bit mask of the components it owns.

## Usage

```c
typedef struct { float x, y; } Position;
typedef struct { float dx, dy; } Velocity;

OPXComponentID POS = opx_component_register(&engine.ecs, sizeof(Position));
OPXComponentID VEL = opx_component_register(&engine.ecs, sizeof(Velocity));

OPXEntity e = opx_entity_create(&engine.ecs);
Position* p = opx_component_add(&engine.ecs, e, POS);   // zero-initialized
p->x = 10;
opx_component_add(&engine.ecs, e, VEL);

static bool move(OPXWorld* w, OPXEntity e, void* user) {
    Position* p = opx_component_get(w, e, POS);
    Velocity* v = opx_component_get(w, e, VEL);
    p->x += v->dx; p->y += v->dy;
    return true;               // false stops iteration
}
opx_world_each(&engine.ecs, opx_mask(POS, VEL, -1, -1, -1, -1, -1, -1), move, NULL);
```

## Cautions

- Component pointers are invalidated when another component of the same type is removed (the last element is swapped in).
- `opx_component_get` returns `NULL` when the entity lacks the component.
- `opx_world_each` scans all 4096 slots; fine for now, not for large worlds.
- Pools allocate `4096 * componentSize` bytes per registered type.
