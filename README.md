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

## Quick start

```bash
make deps              # once: installs the dependencies
make run               # builds the engine and runs the empty starter project
make project my-game   # creates projects/my-game and makes it the active project
make run               # now runs my-game
```

`make run` runs the active project: the one you created last, or the built-in empty starter. Every project follows one standard layout (`assets/`, `audio/`, `input/`, `scenes/`, `scripts/`, `ui/`, `config/`) and the engine refuses to start without it.

Other commands: `make demo` (feature showcase), `make test`, `make release`, `make clean`, `make help`. See [docs/getting-started.md](docs/getting-started.md) and [docs/project-structure.md](docs/project-structure.md).

## Documentation

Full docs (architecture, renderer, UI, audio, ECS, physics, roadmap) live in [`docs/`](docs) and are published with GitHub Pages at https://gbudjeakp.github.io/Opxium/. They are Jekyll pages, so preview them with `make docs` (Docker, http://localhost:4000); a plain static server will show 404s and raw template tags.

## Roadmap

The goal is a 2.5D game. Today there is a tilemap with heights, seeded terrain generation, tile collision, A* pathfinding and a fixed-timestep loop ([docs/world.md](docs/world.md)). Next up is a sprite renderer to draw it in-game. See [docs/roadmap.md](docs/roadmap.md).

## License

MIT License - See LICENSE file for details.
