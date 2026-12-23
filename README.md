# Opxium Game Engine

A lightweight game engine for 2D and 2.5D games, written in C. It draws with Vulkan, runs on macOS, Linux and Windows, and keeps to a few percent of the processor; a computer without a graphics card works too.

## Supports 2D and 2.5D

<table>
  <tr>
    <td align="center"><strong>2D</strong></td>
    <td align="center"><strong>2.5D</strong></td>
  </tr>
  <tr>
    <td><img src="docs/images/tiny.gif" width="100%" alt="A pixel-art character jumps between platforms over water and spikes, collects every coin and goes through a door into a cave" /></td>
    <td><img src="docs/images/coin-quest.gif" width="100%" alt="A character walks around a generated island seen from above, hops up and down ledges and collects coins" /></td>
  </tr>
  <tr>
    <td align="center"><sub>One C file, levels typed as text. Run it with <code>make tiny</code></sub></td>
    <td align="center"><sub>Generated terrain with height. Run it with <code>make tutorial</code></sub></td>
  </tr>
</table>

<p align="center">
  <sub>Both examples built with <strong>Opxium Engine</strong>.</sub>
</p>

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

Levels can also come from [Tiled or LDtk](https://gbudjeakp.github.io/Opxium/#mapfiles), or be built in C with [tile tools and autotiling](https://gbudjeakp.github.io/Opxium/#tiletools). Menus are a line per control:

```c
if (paused) OPX_UI_DIALOG("Paused") {
    opx_ui_slider("Music", &music, 0, 1);
    if (opx_ui_button_styled("Resume", OPX_UI_PRIMARY)) paused = false;
}
```

## Requirements

- GCC or Clang
- Vulkan SDK (1.2+)
- GLFW 3.3+
- pkg-config
- glslc (for shader compilation)
- A Vulkan driver. Without a graphics card, a driver that draws with the processor works: `mesa-vulkan-drivers` on Linux, Mesa from MSYS2 on Windows.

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

**Windows 10 and 11:** install [MSYS2](https://www.msys2.org), open "MSYS2 UCRT64" from the Start menu, and use that terminal for everything ([more](https://gbudjeakp.github.io/Opxium/#windows)):
```bash
pacman -S --needed git make
make deps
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

### A game in its own folder

```bash
make install           # once: the engine goes to ~/.opxium, the opxium command to ~/.local/bin
opxium new my-game     # anywhere: a game in a folder of its own
cd my-game && opxium live
opxium share           # the game in one file, for people who do not have Opxium
opxium update          # later: the newest release of the engine
```

`make run` runs the active project: the one you created last, or the built-in empty starter. Every project follows one standard layout (`assets/`, `audio/`, `input/`, `scenes/`, `scripts/`, `ui/`, `config/`) and the engine refuses to start without it.

New to programming? [Learn C](https://gbudjeakp.github.io/Opxium/learn-c.html) has fourteen short lessons that run in your terminal (`make lesson N=1`, or `make lessons` for all of them) and use the engine's own code as examples. Then build a small game step by step in the [tutorial](https://gbudjeakp.github.io/Opxium/tutorial.html); it also teaches the C you need. `make tutorial` runs the finished game (a 2.5D island and a 2D platformer tower).

Other commands: `make tiny` (the one-file game), `make art FILE=hero.png` (shows the frames and clips in a picture), `make features` (slopes, ladders, moving platforms, tumbling crates, raycasts, generated worlds, autotiling, bouncing balls and camera shake, every ready-made UI control, a choice story with stats, checks and menu screens, rebinding and saves), `make demo` (2.5D terrain, ECS and UI), `make bench` (a stress test with frame timings), `make tutorial`, `make test`, `make debug`, `make release`, `make clean`, `make help`. Builds use every core and are optimized with debug information (`-O2 -g`). Start with [docs/how-it-works.md](docs/how-it-works.md) (how the pieces connect, plus a complete small game), then see the [docs site](https://gbudjeakp.github.io/Opxium/).

## License

MIT License - See LICENSE file for details.
