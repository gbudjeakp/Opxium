# Opxium Game Engine

A lightweight Vulkan-based game engine written in C.

| Coin Quest: a 2.5D island | Tiny: a platformer in one C file |
|:---:|:---:|
| <img src="docs/images/coin-quest.gif" alt="A character walks around a generated island seen from above, hops up and down ledges and collects coins"> | <img src="docs/images/tiny.gif" alt="A pixel-art character jumps between platforms over water and spikes, collects every coin and goes through a door into a cave"> |
| Generated terrain with height, shadows, jumping and a HUD. Run it with `make tutorial` | Levels and art typed in C, animated sprites, a water shader. Run it with `make tiny` |

## Features

- **Two kinds of game:** side-view platformers, and top-down worlds with height (2.5D)
- **Levels are text in your C code:** draw one with characters, say what each character means, done
- **Art as you save it:** animations straight from Aseprite, GIF, Piskel, sprite sheets or folders of PNGs, or typed as pixels in C
- **See changes at once:** save art, a shader or a level file and the running game shows it; `make live` does the same for C code
- **Drawing:** Vulkan sprites and tilemaps, your own shaders, and flat, top-down and isometric cameras; a resizable or fullscreen window
- **Movement:** jumping with coyote time, one-way and moving platforms, slopes, ladders, ledges
- **Worlds:** seeded islands, caves, rooms, rivers and biomes; A* and jump-point pathfinding with smoothing and a request queue; raycasts, line of sight and mouse picking
- **Input:** named actions and analog axes for keyboard, mouse and gamepad, rebindable while the game runs; text entry
- **Game plumbing:** scenes, an asset manager, an ECS, Clay UI, sound and music, save files

## What it looks like

```c
static const OPXLevel MEADOW = {
    .mode  = OPX_SCENE_SIDEVIEW_2D,
    .tiles = "tilesets/tiles_18x18.png",
    .zoom  = 3,
    .rows  = {
        "..........o.o...",
        ".........=====..",
        "..P............F",
        "########..######",
    },
    .legend = {
        {'#', .tile = 4, .top = 22, .flags = OPX_TILE_BLOCKED},   // dirt, with grass on top
        {'=', .tile = 49,           .flags = OPX_TILE_ONEWAY},    // jump up through it
        {'o', .spawn = "coin"}, {'P', .spawn = "player"}, {'F', .spawn = "flag"},
    },
};

hero = opx_assets_art(engine, "sprites/hero.aseprite");           // frames, timings and tags
opx_art_play(&heroAnim, hero, moving ? "walk" : "idle");
```

[`examples/tiny/main.c`](examples/tiny/main.c) is a whole game in one file. Run it with `make tiny`.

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
make doctor            # checks they are all there, and says how to fix what is not
make run               # builds the engine and runs the empty starter project
make project my-game   # creates projects/my-game and makes it the active project
make live              # runs my-game, and starts it again every time you save your C code
```

`make project my-game FROM=tiny` starts from the one-file game instead.

`make run` runs the active project: the one you created last, or the built-in empty starter. Every project follows one standard layout (`assets/`, `audio/`, `input/`, `scenes/`, `scripts/`, `ui/`, `config/`) and the engine refuses to start without it.

New to programming? [Learn C](https://gbudjeakp.github.io/Opxium/learn-c.html) has fourteen short lessons that run in your terminal (`make lesson N=1`, or `make lessons` for all of them) and use the engine's own code as examples. Then build a small game step by step in the [tutorial](https://gbudjeakp.github.io/Opxium/tutorial.html); it also teaches the C you need. `make tutorial` runs the finished game (a 2.5D island and a 2D platformer tower).

Other commands: `make tiny` (the one-file game), `make art FILE=hero.png` (shows the frames and clips in a picture), `make features` (slopes, ladders, moving platforms, raycasts, generated worlds, rebinding and saves), `make demo` (2.5D terrain, ECS and UI), `make tutorial`, `make test`, `make release`, `make clean`, `make help`. Start with [docs/how-it-works.md](docs/how-it-works.md) (how the pieces connect, plus a complete small game), then see the [docs site](https://gbudjeakp.github.io/Opxium/).

## Documentation

The docs are hand-written static pages ([`docs/index.html`](docs/index.html), [`docs/tutorial.html`](docs/tutorial.html) and [`docs/roadmap.html`](docs/roadmap.html), sharing `theme.css`, `prose.css` and `theme.js`), published with GitHub Pages at https://gbudjeakp.github.io/Opxium/. There is no build step: edit the HTML directly, and `make docs` opens it locally. Fonts are self-hosted in `docs/fonts` (SIL OFL), the isometric island on the home page is generated from the engine's terrain generator with `make island-art`, and the roadmap's factory illustration and station tiles are generated from one table in `tools/factory_svg.js` with `make factory-art` (Node). Tutorial screenshots come from `OPXIUM_SCREENSHOT=out.png` on any game; the two GIFs above are recordings of the example games. [docs/how-it-works.md](docs/how-it-works.md) is a plain-markdown copy of the "How Opxium works" section.

## Roadmap

Opxium targets 2D and 2.5D games. Next up is packaging a game so people without the engine can play it. See the [roadmap](https://gbudjeakp.github.io/Opxium/roadmap.html) for what is built and what is planned. Art in the example game is by [Kenney](https://kenney.nl) (CC0); see [CREDITS.md](CREDITS.md).

## License

MIT License - See LICENSE file for details.
