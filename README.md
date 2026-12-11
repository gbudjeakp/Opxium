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
make          # engine library, shaders and the demo project
make demo     # build and run the demo (examples/demo); `make run` does the same
make release  # optimized build
make test     # unit tests
make clean
```

## Making a game

Every game follows one standard layout (`assets/`, `audio/`, `input/`, `scenes/`, `scripts/`, `ui/`, `config/`), and the engine refuses to start without it.

```bash
make new-project NAME=mygame
cd ../mygame
make run
```

See [docs/project-structure.md](docs/project-structure.md) and the working example in [examples/demo](examples/demo). Run a game from its own folder; the engine finds its shaders and default font through the directory it was built in (override with `OPXIUM_ROOT`).

## Documentation

Full docs (architecture, renderer, UI, audio, ECS, physics, roadmap) live in [`docs/`](docs) and are published with GitHub Pages at https://gbudjeakp.github.io/Opxium/.

## Roadmap

The goal is a 2.5D game. Today there is a tilemap with heights, seeded terrain generation, tile collision, A* pathfinding and a fixed-timestep loop ([docs/world.md](docs/world.md)). Next up is a sprite renderer to draw it in-game. See [docs/roadmap.md](docs/roadmap.md).

## License

MIT License - See LICENSE file for details.
