---
title: Roadmap (2.5D)
nav_order: 12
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
- ECS, 3D AABB/sphere collision, math library

## Planned, in rough order

1. **Input extras:** analog sticks and triggers, runtime rebinding.
2. **Sprite renderer:** textured quads, texture loading, sprite sheets, depth sorting, a 2D/iso camera. Extends the UI pipeline with an image atlas and a camera uniform.
3. **Tilemap:** a grid of tile ids with per-tile height and flags, chunked for drawing, loaded from a simple file format.
4. **Terrain and map generation:** procedural generation (noise-based heightmaps, biome rules, room or cave generators) writing into the tilemap, seeded for repeatability.
5. **Tile collision:** a grid-based collision query (blocked, step height) for characters, with the existing physics reserved for dynamic objects.
6. **Pathfinding:** A\* over the tilemap using movement cost and walkability, with path smoothing and a per-agent path request API.
7. **Fixed timestep:** accumulator loop so simulation is independent of frame rate.
8. **Swapchain recreation** on resize, and a depth buffer if the camera needs it.
9. **Scene and asset loading, save data.**

## Status of common questions

| Feature | Status |
|---------|--------|
| Collision | 3D AABB and sphere with impulse response ([physics](physics)). No tile collision or raycasts yet. |
| Pathfinding | Not implemented. |
| Terrain / map creation | Not implemented. |
