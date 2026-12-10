---
title: Getting started
nav_order: 2
---

# Getting started

## Requirements

- A C11 compiler (the Makefile uses `gcc`, which is Apple clang on macOS)
- Vulkan headers and loader, plus MoltenVK on macOS
- GLFW 3.3+
- `pkg-config`
- `glslc` (from shaderc) to compile the GLSL shaders

## Install dependencies

```bash
# macOS or Debian/Ubuntu
make deps
```

On macOS this runs `brew install glfw vulkan-headers vulkan-loader molten-vk shaderc`.

## Build and run

```bash
make          # debug build
make release  # optimized build
make run      # build and run
make shaders  # compile shaders/*.vert|frag to build/shaders/*.spv
make clean
make rebuild
```

{: .important }
Run from the repository root. The engine loads `build/shaders/*.spv` and `assets/font.ttf` relative to the working directory. If either is missing the engine still starts but prints `UI disabled` and shows only the clear color.

## Using the engine in your own `main`

```c
#include "opxium/opxium.h"

int main(void) {
    OpxiumConfig config = opxium_default_config();
    config.appName      = "My Game";
    config.windowWidth  = 1280;
    config.windowHeight = 720;

    OpxiumEngine engine;
    if (opxium_engine_init(&engine, &config) != OPXIUM_SUCCESS) return 1;
    opxium_engine_run(&engine);
    opxium_engine_shutdown(&engine);
    return 0;
}
```

## Project layout

| Path | Contents |
|------|----------|
| `include/opxium/` | Public headers |
| `src/core/` | Engine init, main loop, shutdown ([engine.c](https://github.com/gbudjeakp/Opxium/blob/main/src/core/engine.c)) |
| `src/platform/` | GLFW window |
| `src/renderer/` | Vulkan setup and the UI renderer |
| `src/ui/` | Clay layout (`clay_ui.c`) and the older immediate-mode `ui.c` (unused) |
| `src/audio/`, `src/ecs/`, `src/physics/` | Subsystems |
| `shaders/` | GLSL source |
| `assets/` | Runtime assets (font) |
| `vendor/` | Single-header third-party libraries: `clay.h`, `miniaudio.h`, `stb_truetype.h` |

## Troubleshooting

- **`VK_ERROR_INCOMPATIBLE_DRIVER` (-9)** on macOS: MoltenVK could not reach Metal. This happens inside restricted sandboxes; run from a normal terminal.
- **`glslc: No such file or directory`**: install `shaderc`.
- **`Validation layers requested but not available`**: harmless; install the Vulkan validation layers to silence it.
