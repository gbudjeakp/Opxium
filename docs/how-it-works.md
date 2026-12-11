# How Opxium works

This page explains how the pieces connect, then walks through a small game you can copy. Read it once and the other pages will make sense.

## The big picture

Your game is a normal C program. It creates **one engine object**, hands it a few of your functions (callbacks), and calls `opxium_engine_run`. From then on the engine owns the loop and calls you.

```
your main.c
  opxium_engine_init(&engine, &config)     engine opens a window, GPU, audio, input
  opxium_engine_set_..._callback(...)      you give it your functions
  opxium_engine_run(&engine)               loop runs until the window closes or you quit
  opxium_engine_shutdown(&engine)
```

Everything the engine owns is a field on the `OpxiumEngine` struct, and every callback receives a pointer to it. That is how your code reaches the engine:

| Field | What it is | Page |
|-------|-----------|------|
| `engine->input` | Named actions from `input/controls.json` | [Input](https://gbudjeakp.github.io/Opxium/#input) |
| `engine->audio` | Sound playback | [Audio](https://gbudjeakp.github.io/Opxium/#audio) |
| `engine->ecs` | Entities, components and systems | [ECS](https://gbudjeakp.github.io/Opxium/#ecs) |
| `engine->physics` | 3D rigid-body world | [Physics](https://gbudjeakp.github.io/Opxium/#physics) |
| `engine->uiRenderer` | Draws rectangles and text | [Renderer](https://gbudjeakp.github.io/Opxium/#renderer) |
| `engine->sprites`, `engine->camera` | Draws sprites; turns world positions into screen positions | [Sprites and camera](https://gbudjeakp.github.io/Opxium/#sprites) |
| `engine->scene` | The loaded level: its map, mode and entities | [Assets and scenes](https://gbudjeakp.github.io/Opxium/#scenes) |
| `engine->project` | Your project's folders and file lookup | [Project structure](https://gbudjeakp.github.io/Opxium/#project-structure) |

The engine does **not** own your game data. A tilemap, a player, an inventory: you create them, keep them in your own struct, and give the engine a pointer to it (`userData`) when you register a callback.

## What happens at startup

`opxium_engine_init` does these in order and stops with an error if the first step fails:

1. **Checks your project folders.** All of `assets/ audio/ input/ scenes/ scripts/ ui/ config/` must exist, or you get a message naming what is missing.
2. **Reads `config/game.json`** (title, window size). These override what you put in `OpxiumConfig`.
3. Opens the window and sets up Vulkan.
4. Starts audio, loads `input/controls.json`, and creates the UI renderer.

## What happens every frame

```
poll window events
update input actions          so opx_action_pressed(...) is current
your update callback          once per frame, dt = real frame time
update-phase ECS systems      once per frame
repeat 0 to 5 times, at a constant step (default 1/60 s):
    your fixed-update callback
    fixed-phase ECS systems
    physics step
draw:
    the scene's tilemap       drawn for you, if a scene is loaded
    your draw callback        you queue sprites here
    your UI callback          you declare the HUD here
    present                   sprites are sorted and drawn, then the UI on top
```

Two clocks, on purpose:

- **Update** runs once per rendered frame and gets the real elapsed time. Use it for input handling, menus and animation.
- **Fixed update** runs at a constant step no matter the frame rate. Use it for movement, AI and anything where speed must not change with FPS.

## Where your code goes

| You want to... | Put it in | Hooked up with |
|----------------|-----------|----------------|
| React to buttons, run menus | `scripts/` | `opxium_engine_set_update_callback` |
| Move things, run AI | `scripts/` | `opxium_engine_set_fixed_update_callback`, or an ECS system |
| Draw the world and the HUD | `ui/` | `opxium_engine_set_ui_callback` |
| Change what a key does | `input/controls.json` | nothing, just edit it |
| Change window title or size | `config/game.json` | nothing, just edit it |

Every `.c` file under `scripts/` and `ui/` is compiled automatically, along with `main.c`. You never edit a build file.

## The pieces and how they connect

**Input.** `controls.json` maps an action name to keys and buttons. Your code only ever asks about the name, for example `opx_action_down(&engine->input, "left")`. Remapping never touches code.

**World data.** `OPXTilemap` is a grid of tiles with an id, a height and flags. `opx_terrain_generate` fills one from a seed. `opx_tilemap_move_box` moves a character through it with collision, and `opx_path_find` finds a route across it. They are plain functions that take your map, so they work anywhere in your code.

**ECS.** Instead of one big struct, you can describe things as entities with components (`Position`, `Velocity`) and register a system that runs on every entity having certain components. The engine calls registered systems for you, in the update or fixed phase. Use it when you have many similar things (enemies, pickups). A single player is fine as plain data.

**Drawing.** Two layers. *Sprites* (pictures, tiles, coloured rectangles in the world) are queued from your draw callback with `opx_sprite_draw(&engine->sprites, ...)` and sorted by layer and depth, so the order you queue them in does not matter much. The *UI* (Clay panels and text) is declared in your UI callback and is always drawn on top of the sprites. A scene's tilemap is drawn for you before your draw callback. See [Sprites and camera](https://gbudjeakp.github.io/Opxium/#sprites).

**Audio.** `opx_sound_load` (a file in `audio/`) or `opx_sound_create_tone` (generated) gives you a handle. `opx_sound_play(engine->audio, handle)` plays it.

**Project files.** Use `opx_project_resolve(&engine->project, OPX_DIR_AUDIO, "sfx/jump.wav", path, size)` to turn a name into a real path, rather than building paths by hand.

## A complete small game

A player walks around a generated island. Create it with `make project island`, then replace these files. This code is built and checked to compile.

**`input/controls.json`**

```json
{
  "actions": {
    "left":  ["A", "Left"],
    "right": ["D", "Right"],
    "up":    ["W", "Up"],
    "down":  ["S", "Down"],
    "quit":  ["Escape"]
  }
}
```

**`scripts/game.h`**

```c
#ifndef GAME_H
#define GAME_H

#include "opxium/opxium.h"

typedef struct {
    OPXTilemap map;
    Vec2       player; // world position, 1 unit = 1 tile
} Game;

bool game_init(Game* game);
void game_shutdown(Game* game);
void game_update(OpxiumEngine* engine, float dt, void* userData);       // once per frame
void game_fixed_update(OpxiumEngine* engine, float dt, void* userData); // fixed timestep

#endif
```

**`scripts/game.c`**

```c
#include "scripts/game.h"

bool game_init(Game* game) {
    if (!opx_tilemap_create(&game->map, 48, 48, 1.0f)) return false;

    OPXTerrainParams terrain = opx_terrain_default_params();
    terrain.seed = 7;
    opx_terrain_generate(&game->map, &terrain);

    // Spawn on the land tile nearest the middle
    int bestDist = -1;
    for (int y = 0; y < game->map.height; y++) {
        for (int x = 0; x < game->map.width; x++) {
            if (opx_tilemap_is_blocked(&game->map, x, y)) continue;
            int dx = x - 24, dy = y - 24;
            if (bestDist < 0 || dx * dx + dy * dy < bestDist) {
                bestDist = dx * dx + dy * dy;
                game->player = opx_tilemap_tile_center(&game->map, (OPXTileCoord){x, y});
            }
        }
    }
    return true;
}

void game_shutdown(Game* game) {
    opx_tilemap_destroy(&game->map);
}

void game_update(OpxiumEngine* engine, float dt, void* userData) {
    (void)dt; (void)userData;
    if (opx_action_pressed(&engine->input, "quit"))
        opxium_engine_request_quit(engine);
}

void game_fixed_update(OpxiumEngine* engine, float dt, void* userData) {
    Game* game = userData;
    Vec2 dir = vec2((float)opx_action_down(&engine->input, "right") - (float)opx_action_down(&engine->input, "left"),
                    (float)opx_action_down(&engine->input, "down")  - (float)opx_action_down(&engine->input, "up"));
    if (vec2_len(dir) > 0.0f) dir = vec2_norm(dir);

    const float speed = 5.0f; // tiles per second
    game->player = opx_tilemap_move_box(&game->map, game->player, vec2(0.3f, 0.3f),
                                        vec2_scale(dir, speed * dt), 0.0f, OPX_NO_STEP_LIMIT);
}
```

**`ui/hud.h`**

```c
#ifndef HUD_H
#define HUD_H

#include "opxium/opxium.h"

void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData);

#endif
```

**`ui/hud.c`**

```c
#include "ui/hud.h"
#include "scripts/game.h"
#include <clay.h>

#define TILE_PX 12.0f

void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    (void)input; (void)dt;
    Game* game = userData;
    OPXUIRenderer* r = &engine->uiRenderer;

    // The world: one coloured square per tile, drawn straight through the UI renderer
    static const float colors[5][3] = {{40, 90, 170}, {222, 205, 140}, {88, 160, 80}, {128, 128, 134}, {240, 244, 250}};
    for (int y = 0; y < game->map.height; y++) {
        for (int x = 0; x < game->map.width; x++) {
            const float* c = colors[opx_tilemap_at(&game->map, x, y)->id % 5];
            opx_uirender_rect(r, (float)x * TILE_PX, (float)y * TILE_PX, TILE_PX, TILE_PX, c[0], c[1], c[2], 255);
        }
    }
    opx_uirender_rect(r, game->player.x * TILE_PX - 4, game->player.y * TILE_PX - 4, 8, 8, 230, 60, 60, 255);

    // Clay UI on top
    CLAY(CLAY_ID("Root"), {.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)}, .padding = CLAY_PADDING_ALL(16)}}) {
        CLAY_TEXT(CLAY_STRING("WASD / arrows to move, Esc to quit"),
                  CLAY_TEXT_CONFIG({.fontSize = 18, .textColor = {255, 255, 255, 255}}));
    }
}
```

**`main.c`**

```c
#include "opxium/opxium.h"
#include "scripts/game.h"
#include "ui/hud.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    OpxiumConfig config = opxium_default_config();
    config.projectRoot = ".";

    OpxiumEngine engine;
    if (opxium_engine_init(&engine, &config) != OPXIUM_SUCCESS) return EXIT_FAILURE;

    Game game = {0};
    if (!game_init(&game)) { opxium_engine_shutdown(&engine); return EXIT_FAILURE; }

    opxium_engine_set_update_callback(&engine, game_update, &game);
    opxium_engine_set_fixed_update_callback(&engine, game_fixed_update, &game);
    opxium_engine_set_ui_callback(&engine, hud_draw, &game);

    opxium_engine_run(&engine);

    game_shutdown(&game);
    opxium_engine_shutdown(&engine);
    return EXIT_SUCCESS;
}
```

Run it with `make run`. The key idea is the `Game` struct: you create it in `main`, pass `&game` as `userData` to each callback, and every callback gets it back. That is how your data and the engine's loop connect.

## Where to go next

- Add an enemy that chases the player: call `opx_path_find` from your fixed update, or make enemies ECS entities with a follow system. `examples/demo/scripts/demo.c` does this.
- Add sound: `opx_sound_create_tone` for a quick beep, or put a file in `audio/sfx/` and load it with `opx_assets_sound`.
- Draw something: put a PNG in `assets/sprites/`, load it with `opx_assets_texture` and draw it from a draw callback. The [tutorial](https://gbudjeakp.github.io/Opxium/tutorial.html) walks through it, then adds animation, maps, a 2.5D island and a 2D platformer.
- Change the terrain: edit the `OPXTerrainParams` (seed, water level, height). See [World](https://gbudjeakp.github.io/Opxium/#world).
- Read the demo: `make demo` runs it, and its source in `examples/demo` shows the world, pathfinding and ECS together. `make tutorial` runs Coin Quest, which shows sprites, scenes and gravity.
