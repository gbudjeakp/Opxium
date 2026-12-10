---
title: Architecture
nav_order: 4
---

# Architecture

All engine state lives in one `OpxiumEngine` struct ([engine.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/engine.h)). Subsystems are plain C modules with `init`/`destroy` pairs and no global state, except Clay, which keeps its own context.

## Initialization order

`opxium_engine_init` creates things in this order and tears them down in reverse:

0. Project layout check (`opx_project_open`) and `config/game.json` overrides. Fails before anything else if a standard folder is missing.
1. GLFW window
2. Vulkan instance (adds the portability extension on macOS)
3. Window surface
4. Physical device pick, then logical device and queues
5. Swapchain
6. Renderer: render pass, framebuffers, command pool
7. Command buffers (one per frame in flight) and sync objects (semaphores and fences)
8. ECS world, physics world, audio engine, input action map (`input/controls.json`)
9. UI renderer and Clay (non-fatal: on failure the engine runs without UI)

Failures in steps 0 to 7 clean up what was created and return an `OpxiumResult` error.

## Main loop

`opxium_engine_run` repeats until the window closes or `opxium_engine_request_quit` is called:

```
poll window events
update input actions
update callback          (your scripts/ code, optional)
physics step (dt fixed at 1/60)
draw_frame:
    wait for this frame's fence
    update UI   (mouse input, Clay begin, ui callback, Clay end, queue draw commands)
    acquire swapchain image
    record command buffer (clear, then UI draw)
    submit, present
```

`MAX_FRAMES_IN_FLIGHT` is 2, so CPU work for frame N+1 overlaps GPU work for frame N. Per-frame resources (command buffer, semaphores, fence, UI vertex buffer) are indexed by `currentFrame`.

{: .note }
The physics step uses a constant `1/60` per rendered frame, so simulation speed follows the frame rate. A fixed-timestep accumulator is on the [roadmap](roadmap).

## Coordinates and HiDPI

UI layout uses logical window units (what GLFW reports for the window and cursor). The swapchain is in physical pixels, which is larger on Retina displays. The UI vertex shader converts logical units to clip space with a push constant, so layout and mouse input stay in the same space regardless of DPI.

## Known gaps

- The swapchain is not recreated on resize (`TODO` in `draw_frame`).
- Present and submit results are not checked.
