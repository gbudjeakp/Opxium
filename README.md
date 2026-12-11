# Opxium Game Engine

A lightweight Vulkan-based game engine written in C.
<img width="1384" height="794" alt="Screenshot 2026-12-10 at 7 45 12 PM" src="https://github.com/user-attachments/assets/6b7887db-e981-4455-99b6-ea6580093be8" />


## Supports 2D and 2.5D

<table>
  <tr>
    <td align="center"><strong>2D</strong></td>
    <td align="center"><strong>2.5D</strong></td>
  </tr>
  <tr>
    <td><img src="https://github.com/user-attachments/assets/a77d7506-c4ae-400e-bb4b-28875bbbefbd" width="100%" /></td>
    <td><img src="https://github.com/user-attachments/assets/991a29ec-88c4-415e-b68e-f9a4d2623e18" width="100%" /></td>
  </tr>
</table>

<p align="center">
  <sub>Both examples built with <strong>Oxium Engine</strong>.</sub>
</p>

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

New to programming? [Learn C](https://gbudjeakp.github.io/Opxium/learn-c.html) has fourteen short lessons that run in your terminal (`make lesson N=1`, or `make lessons` for all of them) and use the engine's own code as examples. Then build a small game step by step in the [tutorial](https://gbudjeakp.github.io/Opxium/tutorial.html); it also teaches the C you need. `make tutorial` runs the finished game (a 2.5D island and a 2D platformer tower).

Other commands: `make demo` (feature showcase), `make tutorial`, `make test`, `make release`, `make clean`, `make help`. Start with [docs/how-it-works.md](docs/how-it-works.md) (how the pieces connect, plus a complete small game), then see the [docs site](https://gbudjeakp.github.io/Opxium/).

## Documentation

The docs are hand-written static pages ([`docs/index.html`](docs/index.html), [`docs/tutorial.html`](docs/tutorial.html) and [`docs/roadmap.html`](docs/roadmap.html), sharing `theme.css`, `prose.css` and `theme.js`), published with GitHub Pages at https://gbudjeakp.github.io/Opxium/. There is no build step: edit the HTML directly, and `make docs` opens it locally. Fonts are self-hosted in `docs/fonts` (SIL OFL), the isometric island on the home page is generated from the engine's terrain generator with `make island-art`, and the roadmap's factory illustration and station tiles are generated from one table in `tools/factory_svg.js` with `make factory-art` (Node). Tutorial screenshots come from `OPXIUM_SCREENSHOT=out.png` on any game. [docs/how-it-works.md](docs/how-it-works.md) is a plain-markdown copy of the "How Opxium works" section.

## Roadmap

Opxium targets 2D and 2.5D games. Built so far: sprites, animation and cameras; tilemaps with heights and seeded terrain; scenes and an asset manager; gravity for top-down 2.5D and side-view platformers; tile collision; A* pathfinding; an ECS; UI; sound. Next up are tile raycasts. See the [roadmap](https://gbudjeakp.github.io/Opxium/roadmap.html). Art in the example game is by [Kenney](https://kenney.nl) (CC0); see [CREDITS.md](CREDITS.md).

## License

MIT License - See LICENSE file for details.
