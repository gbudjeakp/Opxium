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
make          # engine library, shaders and the demo project
make demo     # build and run the demo (examples/demo); `make run` does the same
make release  # optimized build
make lib      # only libopxium.a and the shaders
make test     # unit tests (project layout, input map)
make clean
make rebuild
```

## Make your own game

```bash
make new-project NAME=mygame
cd ../mygame
make run
```

This creates a project that follows the [standard layout](project-structure) (assets, audio, input, scenes, scripts, ui, config). Run a game from its own folder. The engine finds its shaders and default font through the directory it was built in; set `OPXIUM_ROOT` if you move the engine.

{: .important }
A game folder missing any standard folder is rejected at startup with a message listing what is missing. If the UI shaders or default font cannot be found, the engine still starts but prints `UI disabled` and shows only the clear color.

## What a game's `main.c` looks like

```c
#include "opxium/opxium.h"

int main(void) {
    OpxiumConfig config = opxium_default_config();   // title/size come from config/game.json
    config.projectRoot = ".";

    OpxiumEngine engine;
    if (opxium_engine_init(&engine, &config) != OPXIUM_SUCCESS) return 1;

    opxium_engine_set_update_callback(&engine, game_update, NULL); // scripts/
    opxium_engine_set_ui_callback(&engine, hud_draw, NULL);        // ui/

    opxium_engine_run(&engine);
    opxium_engine_shutdown(&engine);
    return 0;
}
```

## Engine repository layout

| Path | Contents |
|------|----------|
| `include/opxium/` | Public headers |
| `src/core/` | Engine init, main loop, shutdown, project layout (`engine.c`, `project.c`) |
| `src/platform/` | GLFW window |
| `src/renderer/` | Vulkan setup and the UI renderer |
| `src/input/` | Action-map input |
| `src/ui/` | Clay plumbing (`clay_ui.c`) and the older immediate-mode `ui.c` (unused) |
| `src/audio/`, `src/ecs/`, `src/physics/`, `src/world/` | Subsystems (`world` = tilemap, terrain, pathfinding) |
| `shaders/`, `resources/` | Engine GLSL and the default font |
| `mk/`, `templates/`, `tools/` | Build rules for games, the project scaffold, the generator script |
| `examples/demo/` | A complete game project |
| `vendor/` | Single-header third-party libraries: `clay.h`, `miniaudio.h`, `stb_truetype.h`, `cJSON` |

## Troubleshooting

- **`VK_ERROR_INCOMPATIBLE_DRIVER` (-9)** on macOS: MoltenVK could not reach Metal. This happens inside restricted sandboxes; run from a normal terminal.
- **`glslc: No such file or directory`**: install `shaderc`.
- **`Validation layers requested but not available`**: harmless; install the Vulkan validation layers to silence it.
