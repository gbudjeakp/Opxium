---
title: Roadmap (2.5D)
nav_order: 13
---

# Roadmap

Target: a **2.5D game**, meaning a 2D tile world drawn with depth cues (layered sprites, height, perspective or isometric camera) rather than full 3D meshes.

## Done

- Vulkan window, swapchain, render pass, frame sync
- Batched 2D UI rendering with text
- Clay layout and mouse input
- Audio playback and generated tones
- Standard project layout, enforced at startup, with a project scaffold
- Action-based input (keyboard, mouse, gamepad buttons) from `input/controls.json`
- Tilemap with heights, JSON load/save ([world](world))
- Seeded procedural terrain generation
- Tile collision (box movement with step height) and A* pathfinding
- Fixed-timestep simulation loop with a fixed-update callback
- ECS with engine-run systems (update and fixed-update phases), 3D AABB/sphere collision, math library

## Planned, in rough order

1. **Sprite renderer:** textured quads, texture loading, sprite sheets, depth sorting, a 2D/iso camera. Extends the UI pipeline with an image atlas and a camera uniform. This is also what will draw tilemaps in-game; today the demo draws a flat minimap with rectangles.
2. **Input extras:** analog sticks and triggers, runtime rebinding.
3. **Pathfinding extras:** path smoothing, a request queue, and jump-point search for large maps.
4. **More generators:** caves and rooms, rivers, biome rules.
5. **Tile raycasts** (line of sight), 2D shape colliders, and height-aware dynamic bodies that rest on the tilemap surface.
6. **Swapchain recreation** on resize, and a depth buffer if the camera needs it.
7. **Scene loading** from `scenes/`, asset loading from `assets/`, and save data.

## Where things stand

| Feature | Status |
|---------|--------|
| Collision | 3D AABB and sphere with impulse response ([physics](physics)); tile collision for grid characters ([world](world)). No raycasts yet. |
| Pathfinding | A* on the tilemap with height limits and diagonals ([world](world)). |
| Terrain / map creation | Seeded noise terrain, islands, JSON maps ([world](world)). Not yet drawn in 3D or with sprites. |
