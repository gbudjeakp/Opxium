# Opxium Game Engine

A lightweight Vulkan-based game engine written in C.
<img width="1384" height="794" alt="Screenshot 2026-12-10 at 7 45 12 PM" src="https://github.com/user-attachments/assets/6b7887db-e981-4455-99b6-ea6580093be8" />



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

Other commands: `make demo` (feature showcase), `make test`, `make release`, `make clean`, `make help`. Start with [docs/how-it-works.md](docs/how-it-works.md) (how the pieces connect, plus a complete small game), then see the [docs site](https://gbudjeakp.github.io/Opxium/).

## Documentation

The docs are hand-written static pages ([`docs/index.html`](docs/index.html) and [`docs/roadmap.html`](docs/roadmap.html), sharing `theme.css` and `theme.js`), published with GitHub Pages at https://gbudjeakp.github.io/Opxium/. There is no build step: edit the HTML directly, and `make docs` opens it locally. Fonts are self-hosted in `docs/fonts` (SIL OFL), the isometric island on the home page is generated from the engine's terrain generator with `make island-art`, and the roadmap's factory illustration comes from `make factory-art` (Node). [docs/how-it-works.md](docs/how-it-works.md) is a plain-markdown copy of the "How Opxium works" section.

## Roadmap

The goal is a 2.5D game. Today there is a tilemap with heights, seeded terrain generation, tile collision, A* pathfinding and a fixed-timestep loop ([docs](https://gbudjeakp.github.io/Opxium/#world)). Next up is a sprite renderer to draw it in-game. See the [roadmap](https://gbudjeakp.github.io/Opxium/roadmap.html).

## License

MIT License - See LICENSE file for details.
