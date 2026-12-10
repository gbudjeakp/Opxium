---
title: Home
nav_order: 1
permalink: /
---

# Opxium

Opxium is a small game engine written in C11. It renders with Vulkan (through MoltenVK on macOS), opens windows with GLFW, draws its UI with [Clay](https://github.com/nicbarker/clay) and plays sound with [miniaudio](https://miniaud.io). The long-term goal is a **2.5D game**: a 2D tile world with depth, sprites and height.

## What exists today

| Area | State |
|------|-------|
| [Renderer](renderer) | Vulkan instance/device/swapchain, render pass, per-frame sync, 2D batched UI pipeline |
| [UI](ui) | Clay layout rendered with a font atlas; demo panel with button and slider |
| [Audio](audio) | miniaudio engine, file playback, generated tones, master volume |
| [ECS](ecs) | Sparse-set entity component system (not yet used by the engine loop) |
| [Physics](physics) | 3D AABB/sphere collision with impulse resolution (not yet fed any bodies) |
| [Math](math) | Header-only Vec2/3/4, Quat, Mat4 |

## What does not exist yet

Sprites/textures, a camera, tilemaps and terrain generation, pathfinding, keyboard input, 2D collision, and scene/asset loading. See the [roadmap](roadmap) for how these are planned for 2.5D.

## Where to start

1. [Getting started](getting-started): install dependencies, build, run.
2. [Architecture](architecture): how init, the main loop and shutdown fit together.
3. Subsystem pages in the sidebar.
