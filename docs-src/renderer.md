---
title: Renderer
nav_order: 6
---

# Renderer

## Vulkan core

| File | Responsibility |
|------|----------------|
| `src/renderer/instance.c` | Instance, optional validation layers, macOS portability enumeration |
| `src/renderer/surface.c` | GLFW surface |
| `src/renderer/device.c` | Physical device selection (graphics + present queue, swapchain support), logical device, `VK_KHR_portability_subset` when exposed |
| `src/renderer/swapchain.c` | Surface format (prefers `B8G8R8A8_SRGB`), present mode (prefers mailbox, falls back to FIFO), image views |
| `src/renderer/renderer.c` | Single color render pass, one framebuffer per swapchain image, command pool |

Each frame clears to a dark blue and then draws the UI inside the same render pass.

## UI renderer

`OPXUIRenderer` ([ui_renderer.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/ui_renderer.h)) is a batched 2D renderer used for rectangles and text.

- **Pipeline:** one graphics pipeline with alpha blending, dynamic viewport and scissor, and no depth test.
- **Shaders:** `shaders/ui.vert` maps logical coordinates to clip space using a `vec2` push constant. `shaders/ui.frag` multiplies the vertex color alpha by an R8 atlas sample.
- **Atlas:** a 512x512 `R8_UNORM` texture. ASCII 32 to 126 are baked from the engine's default font (`resources/fonts/default.ttf`) at 48 px with `stb_truetype`. A 4x4 white block in the corner lets solid rectangles use the same shader.
- **Vertices:** up to 49,152 per frame (8,192 quads) in a host-visible buffer, one buffer per frame in flight.
- **Color:** colors are given as sRGB 0 to 255. When the swapchain is an sRGB format they are converted to linear before upload so they look as authored.

### API

```c
opx_uirender_begin(r, frameIndex, logicalW, logicalH);
opx_uirender_rect(r, x, y, w, h, red, green, blue, alpha);
opx_uirender_text(r, x, y, fontSize, "text", len, red, green, blue, alpha);
opx_uirender_record(r, commandBuffer, swapchainExtent); // inside a render pass
```

## Limits

No textures other than the font, no rounded corners, no clipping (Clay scissor commands are ignored), no depth buffer. The 2.5D renderer will add sprites, a camera and depth; see the [roadmap](roadmap).
