---
title: Physics and collision
nav_order: 10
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
- Shapes are 3D. For a 2.5D game you would typically use one of the Y/Z axes as height and either ignore it or add a 2D tile collision layer; see the [roadmap](roadmap).
