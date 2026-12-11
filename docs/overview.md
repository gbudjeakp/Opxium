---
title: Overview
nav_order: 1
permalink: /overview/
---

# Opxium

Opxium is a small game engine written in C11. It renders with Vulkan (through MoltenVK on macOS), opens windows with GLFW, draws its UI with [Clay](https://github.com/nicbarker/clay) and plays sound with [miniaudio](https://miniaud.io). The long-term goal is a **2.5D game**: a 2D tile world with depth, sprites and height.

## What exists today

| Area | State |
|------|-------|
| [Renderer](renderer) | Vulkan instance/device/swapchain, render pass, per-frame sync, 2D batched UI pipeline |
| [UI](ui) | Clay layout rendered with a font atlas; game UI lives in the project's `ui/` folder |
| [Input](input) | Named actions mapped to keys, mouse and gamepad buttons by `input/controls.json` |
| [Project structure](project-structure) | Standard game folder layout, enforced at startup, with `make project <name>` to scaffold one and `make run` to run it |
| [Audio](audio) | miniaudio engine, file playback, generated tones, master volume |
| [ECS](ecs) | Sparse-set entity component system; the engine runs registered systems each frame and at the fixed timestep |
| [World](world) | Tilemap with heights, seeded terrain generation, tile collision, A* pathfinding, fixed timestep |
| [Physics](physics) | 3D AABB/sphere collision with impulse resolution (not yet fed any bodies) |
| [Math](math) | Header-only Vec2/3/4, Quat, Mat4 |

## What does not exist yet

Sprites and textures, a camera, in-game rendering of tilemaps, raycasts, text input, analog gamepad input, and scene/asset loading. See the [roadmap](roadmap) for how these are planned for 2.5D.

## Where to start

1. [Getting started](getting-started): install dependencies, build, run.
2. [Project structure](project-structure): the folder layout every game follows, and how to create one.
3. [Architecture](architecture): how init, the main loop and shutdown fit together.
4. Subsystem pages in the sidebar.
