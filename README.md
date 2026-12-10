# Opxium Game Engine

A lightweight Vulkan-based game engine written in C.

## Features

- **Vulkan Rendering** - Modern GPU-accelerated rendering
- **GLFW Window Management** - Cross-platform window and input handling
- **Validation Layers** - Debug support with Vulkan validation
- **Modular Architecture** - Clean separation of concerns
- **Swapchain Management** - Proper present mode and format selection


## Requirements

- GCC or Clang
- Vulkan SDK (1.2+)
- GLFW 3.3+
- pkg-config
- glslc (for shader compilation)

### Installing Dependencies

**macOS:**
```bash
make deps
```

Or manually:
```bash
brew install glfw vulkan-headers vulkan-loader molten-vk shaderc
```

**Ubuntu/Debian:**
```bash
make deps
```

Or manually:
```bash
sudo apt-get install libglfw3-dev libvulkan-dev vulkan-validationlayers-dev glslc
```

**Arch Linux:**
```bash
sudo pacman -S glfw-x11 vulkan-devel glslang
```

**Fedora:**
```bash
sudo dnf install glfw-devel vulkan-devel glslc
```

## Building

```bash
# Debug build (default)
make

# Release build (optimized)
make release

# Build and run
make run

# Compile shaders
make shaders

# Clean build artifacts
make clean

# Full rebuild
make rebuild
```

Run from the repo root: the engine loads `build/shaders/*.spv` and `assets/font.ttf` relative to the working directory. `make` compiles the GLSL in `shaders/` with `glslc`.

## Usage

```c
#include "opxium/opxium.h"

int main() {
    OpxiumConfig config = opxium_default_config();
    config.appName = "My Game";
    config.windowWidth = 1280;
    config.windowHeight = 720;

    OpxiumEngine engine;
    if (opxium_engine_init(&engine, &config) != OPXIUM_SUCCESS) {
        return 1;
    }

    opxium_engine_run(&engine);
    opxium_engine_shutdown(&engine);

    return 0;
}
```

## Documentation

Full docs (architecture, renderer, UI, audio, ECS, physics, roadmap) live in [`docs/`](docs) and are published with GitHub Pages at https://gbudjeakp.github.io/Opxium/.

## Roadmap

The goal is a 2.5D game. Collision exists (3D AABB/sphere); pathfinding, tilemaps and terrain generation are planned. See [docs/roadmap.md](docs/roadmap.md).

## License

MIT License - See LICENSE file for details.
