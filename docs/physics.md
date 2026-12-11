---
title: Physics and collision
nav_order: 11
---

# Physics and collision

[physics.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/physics.h) implements a small 3D rigid-body world. It is stepped from the main loop (`opx_physics_step`) but the engine does not create any bodies yet, so nothing moves until game code adds some.

## Bodies

`opx_body_create(world, position, mass)` returns a body id. A mass of `0` makes a static body. Dynamic bodies get gravity (`OPX_GRAVITY`, -9.81 on Y), restitution 0.3 and light linear damping. Limits: `OPX_MAX_BODIES` = 1024.

Use `opx_body_apply_force` (accumulated per step) and `opx_body_apply_impulse` (instant velocity change).

## Colliders

| Shape | Add with |
|-------|----------|
| Axis-aligned box | `opx_collider_add_aabb(world, body, halfExtents)` |
| Sphere | `opx_collider_add_sphere(world, body, radius)` |

Set `isTrigger` on a collider to get collision callbacks without any physical response. Register `world->onCollision` to receive an `OPXContact` (bodies, normal from A to B, penetration depth, contact point).

## Step

1. Integrate forces into velocity and velocity into position (semi-implicit Euler).
2. Test every collider pair (O(n²) broadphase), AABB/AABB, sphere/sphere and AABB/sphere.
3. For hits: call the callback, then unless either side is a trigger apply positional correction (with a small slop) and an impulse using the lower restitution of the pair.

The test functions `opx_aabb_vs_aabb`, `opx_sphere_vs_sphere` and `opx_aabb_vs_sphere` are public and usable on their own, for example for queries.

## Known limitations

- The collider-to-body link is stored in `collider.offset.x`, so collider `offset` cannot be used as a local offset.
- No rotation response (angular velocity is stored but not integrated), no friction, no raycasts.
- Broadphase is quadratic, so it suits a few hundred colliders.
- Shapes are 3D. For a 2.5D game, characters on the grid should use [tile collision](world#tile-collision) instead, and keep this world for dynamic objects.

## Using it for 2.5D

Short answer: use [tile collision](world#tile-collision) for anything that walks on the grid, and treat this world as a general 3D toolbox, not the 2.5D solution. It does not understand tilemaps yet.

- **Axes do not line up.** Gravity is `-9.81` on Y (Y is up here), but the tilemap uses X and Y as the ground plane with Y pointing down the screen, and height is a separate per-tile value. If you use both, pick a mapping yourself, for example physics X to tile X, physics Z to tile Y, and physics Y to height, and set `world->gravity` accordingly.
- **No terrain contact.** Bodies do not collide with tile heights or blocked tiles. A falling body would pass through the ground unless you add static colliders for it.
- **Good fits today:** trigger volumes (pickups, damage zones), sphere projectiles and simple dynamic props, where you supply the ground yourself.
- **Planned:** height-aware dynamic bodies that rest on the tilemap surface and stop at blocked tiles. Until then, characters and AI should use `opx_tilemap_move_box`.
