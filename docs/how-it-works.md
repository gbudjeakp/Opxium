# How Opxium works

This page explains how the pieces connect, then walks through a small game you can copy. Read it once and the other pages will make sense.

## The big picture

Your game is a normal C program. It writes a few functions, hands them to the engine with `opx_game_run`, and from then on the engine owns the loop and calls you.

```
your main.c
  opx_game_run(&(OPXGame){ ... })      you give it your functions
      opens a window, the GPU, audio and input
      .start                           once: load art, register levels
      .update .fixedUpdate .draw .ui   over and over, until the window closes or you quit
      .stop                            once, at the end
```

Everything the engine owns is a field on the `OpxiumEngine` struct, and every callback receives a pointer to it. That is how your code reaches the engine:

| Field | What it is | Page |
|---|---|---|
| `engine->input` | Named actions from `input/controls.json` | [Input](https://gbudjeakp.github.io/Opxium/#input) |
| `engine->audio` | Sound playback | [Audio](https://gbudjeakp.github.io/Opxium/#audio) |
| `engine->ecs` | Entities, components and systems | [ECS](https://gbudjeakp.github.io/Opxium/#ecs) |
| `engine->physics` | Rigid bodies: crates, balls, chains, wheels and other loose objects | [Physics](https://gbudjeakp.github.io/Opxium/#physics) |
| `engine->uiRenderer` | Draws rectangles and text | [Renderer](https://gbudjeakp.github.io/Opxium/#renderer) |
| `engine->sprites`, `engine->camera` | Draws sprites; turns world positions into screen positions | [Sprites and camera](https://gbudjeakp.github.io/Opxium/#sprites) |
| `engine->scene` | The loaded level: its map, mode and entities | [Assets and levels](https://gbudjeakp.github.io/Opxium/#scenes) |
| `engine->project` | Your project's folders and file lookup | [Project structure](https://gbudjeakp.github.io/Opxium/#project-structure) |

The engine does **not** own your game data. A tilemap, a player, an inventory: you create them, keep them in your own struct, and give the engine a pointer to it (`.data`). Every function of yours gets it back as `userData`.

## What happens at startup

`opx_game_run` does these in order. It stops with a message if your folders or the window fail:

1. **Checks your project folders.** All of `assets/ audio/ input/ scenes/ scripts/ ui/ config/` must exist, or you get a message naming what is missing.
2. **Reads `config/game.json`** (title, window size).
3. Opens the window and sets up Vulkan.
4. Starts audio, loads `input/controls.json`, and creates the UI renderer.
5. Calls your `.start`.

## What happens every frame

```
poll window events
update input actions          so opx_action_pressed(...) is current
your update callback          once per frame, dt = game time (0 while paused)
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
sleep                         until the next frame is due, so the computer stays cool
```

Two clocks, on purpose:

- **Update** runs once per rendered frame and gets the elapsed game time (`engine->realDeltaTime` is the real time, which goes on during a pause). Use it for input handling, menus and animation.
- **Fixed update** runs at a constant step no matter the frame rate. Use it for movement, AI and anything where speed must not change with FPS.

## Where your code goes

| You want to... | Put it in | Hooked up with |
|---|---|---|
| React to buttons, run menus | `scripts/` | `.update` |
| Move things, run AI | `scripts/` | `.fixedUpdate`, or an ECS system |
| Draw characters and objects | `scripts/` | `.draw` |
| Draw the HUD and menus | `ui/` | `.ui` |
| Describe a level and what is in it | `scripts/`, as an [`OPXLevel`](https://gbudjeakp.github.io/Opxium/#levels) | `opx_level_register`, `opx_scene_register` for each entity type, `opx_scene_change` |
| Add a picture or an animation | `assets/sprites/` | [`opx_assets_art`](https://gbudjeakp.github.io/Opxium/#art) |
| Make something glow or wobble | `assets/shaders/` | [`opx_assets_shader`](https://gbudjeakp.github.io/Opxium/#shaders) |
| Change what a key does | `input/controls.json` | nothing, just edit it |
| Change window title or size | `config/game.json` | nothing, just edit it |

Every `.c` file under `scripts/` and `ui/` is compiled automatically, along with `main.c`. You never edit a build file.

## The pieces and how they connect

**Input.** `controls.json` maps an action name to keys and buttons. Your code only ever asks about the name, for example `opx_action_down(&engine->input, "left")`. Remapping never touches code, and players can do it while the game runs. For analog sticks there are axes, `opx_axis(&engine->input, "move_x")`.

**Levels.** A level is a picture made of characters, plus a legend that says what each character means: a tile, or something to create there. `opx_level_register` gives it a name and `opx_scene_change` goes to it. The engine makes the tilemap, draws it, and calls your spawners for the rest. See [Levels in C](https://gbudjeakp.github.io/Opxium/#levels).

**Art.** `opx_assets_art(engine, "sprites/hero.aseprite")` reads the frames, their timings and their named clips. `opx_art_play(&player, hero, "walk")` plays one and `opx_art_draw` draws it. See [Art and animation](https://gbudjeakp.github.io/Opxium/#art).

**World data.** `OPXTilemap` is a grid of tiles with an id, a height and flags. `opx_terrain_generate` fills one from a seed. `opx_tilemap_move_box` moves a character through it with collision, `opx_path_find` finds a route across it, and `opx_tilemap_raycast` checks what a straight line hits. There are generators for caves, rooms, rivers and biomes too, and [tile tools](https://gbudjeakp.github.io/Opxium/#tiletools) to fill, draw and autotile a map from C. They are plain functions that take your map, so they work anywhere in your code. Levels can also be drawn in [Tiled or LDtk](https://gbudjeakp.github.io/Opxium/#mapfiles) and saved in `scenes/`.

**ECS.** Instead of one big struct, you can describe things as entities with components (`Position`, `Velocity`) and register a system that runs on every entity having certain components. The engine calls registered systems for you, in the update or fixed phase. Use it when you have many similar things (enemies, pickups). A single player is fine as plain data.

**Drawing.** Two layers. *Sprites* (pictures, tiles, coloured rectangles in the world) are queued from your draw callback with `opx_sprite_draw(&engine->sprites, ...)` and sorted by layer and depth, so the order you queue them in does not matter much. The *UI* is declared in your UI callback and is always drawn on top of the sprites: ready-made controls (`opx_ui_button`, `opx_ui_slider`, `OPX_UI_DIALOG` ...), or your own Clay panels, or both. See [Controls](https://gbudjeakp.github.io/Opxium/#widgets). A scene's tilemap is drawn for you before your draw callback. See [Sprites and camera](https://gbudjeakp.github.io/Opxium/#sprites).

**Audio.** `opx_sound_load` (a file in `audio/`) or `opx_sound_create_tone` (generated) gives you a handle. `opx_sound_play(engine->audio, handle)` plays it, and `opx_music_play(engine, "music/forest.ogg", 1.5f)` crossfades music. Volume groups (effects, music, voice, menus) give an options screen its sliders.

**Stories and stats.** A story file in `assets/story/` holds passages, choices and the numbers they change; `opx_ui_story` shows one with its choices as buttons. `OPXStats` keeps a character's numbers with bonuses from gear, and `opx_check` rolls a skill against a difficulty. See [Stories and stats](https://gbudjeakp.github.io/Opxium/#story).

**Gameplay helpers.** Pause, slow motion, hit stop and screen fades are one call each, `engine->events` lets parts of a game tell each other what happened, `OPXStateMachine` runs enemies and menus, and `OPXGrid` finds what is near. See [Gameplay helpers](https://gbudjeakp.github.io/Opxium/#gameplay).

**Saves.** `opx_save_write` and `opx_save_load` keep named values in `saves/`. See [Saves](https://gbudjeakp.github.io/Opxium/#saves).

**Project files.** Use `opx_project_resolve(&engine->project, OPX_DIR_AUDIO, "sfx/jump.wav", path, size)` to turn a name into a real path, rather than building paths by hand.

## A complete small game

A player walks around a generated island. Create it with `make project island FROM=tiny`, then replace these two files and use `make live`. This code is built and run before it goes on this page.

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

**`main.c`**

```c
#include "opxium/opxium.h"
#include <clay.h>

// ── Pictures: one character is one pixel ──────────────────────────────────────

// In the order the terrain generator numbers its tiles: water, sand, grass, rock, snow
static const OPXPixelArt TILES = {
    .frameH = 4,
    .rows = {
        "bbbb", "bBBb", "bbbb", "Bbbb",
        "yyyy", "yyYy", "yyyy", "Yyyy",
        "gggg", "gGgg", "gggg", "gggG",
        "rrrr", "rRrr", "rrrR", "rrrr",
        "wwww", "wwww", "wWww", "wwww",
    },
    .colors = {{'b', 0x2A5CAA}, {'B', 0x3F74C4}, {'y', 0xDECD8C}, {'Y', 0xCDBA76}, {'g', 0x58A050},
               {'G', 0x6BB562}, {'r', 0x808086}, {'R', 0x94949A}, {'w', 0xF0F4FA}, {'W', 0xDCE4F0}},
};

static const OPXPixelArt HERO = {
    .rows   = { ".rr.", "rssr", "rbbr", ".bb." },
    .colors = {{'r', 0xC8413B}, {'s', 0xF2C49B}, {'b', 0x2A2433}},
};

// ── The level: made by the terrain generator instead of drawn ─────────────────

static void build_island(OPXScene* scene, void* userData) {
    (void)userData;
    OPXTerrainParams terrain = opx_terrain_default_params();
    terrain.seed = 7;
    opx_terrain_generate(&scene->map, &terrain);

    // Start on the land nearest the middle
    OPXTileCoord best = {0, 0};
    int bestDist = -1;
    for (int y = 0; y < scene->map.height; y++) {
        for (int x = 0; x < scene->map.width; x++) {
            opx_tilemap_at(&scene->map, x, y)->height = 0;   // no hills, to keep this short
            int dx = x - 24, dy = y - 24, dist = dx * dx + dy * dy;
            if (opx_tilemap_is_blocked(&scene->map, x, y) || (bestDist >= 0 && dist >= bestDist)) continue;
            bestDist = dist;
            best     = (OPXTileCoord){x, y};
        }
    }
    opx_scene_add(scene, "player", best.x, best.y);
}

static const OPXLevel ISLAND = {
    .mode       = OPX_SCENE_TOPDOWN_25D,
    .pixels     = &TILES,
    .width      = 48,
    .height     = 48,
    .zoom       = 8,
    .background = {42, 92, 170},
    .build      = build_island,
};

// ── The game ──────────────────────────────────────────────────────────────────

typedef struct {
    Vec2         player;   // where the hero is, in the level's pixels
    OPXArtPlayer picture;
} Game;

// Called for the "player" the level asked for
static void spawn_player(const OPXSpawnContext* ctx) {
    Game* game   = ctx->userData;
    game->player = vec2(ctx->entity->position.x, ctx->entity->position.y);
}

static bool start(OpxiumEngine* engine, void* userData) {
    Game* game = userData;
    opx_art_play(&game->picture, opx_assets_pixels(engine, "hero", &HERO), NULL);
    opx_scene_register(engine, "player", spawn_player, game);
    opx_level_register(engine, "island", &ISLAND, game);
    opx_scene_change(engine, "island");
    return true;
}

static void update(OpxiumEngine* engine, float dt, void* userData) {
    Game* game = userData;
    if (opx_action_pressed(&engine->input, "quit")) opxium_engine_request_quit(engine);
    opx_camera_follow(&engine->camera, game->player, dt, 8.0f);
}

static void fixed_update(OpxiumEngine* engine, float dt, void* userData) {
    Game* game = userData;
    if (!engine->sceneLoaded) return;
    Vec2 dir = vec2((float)opx_action_down(&engine->input, "right") - (float)opx_action_down(&engine->input, "left"),
                    (float)opx_action_down(&engine->input, "down")  - (float)opx_action_down(&engine->input, "up"));
    if (vec2_len(dir) > 0.0f) dir = vec2_norm(dir);

    const float speed = 20.0f;   // pixels of the level per second: 5 tiles
    game->player = opx_tilemap_move_box(&engine->scene.map, game->player, vec2(1.2f, 1.2f),
                                        vec2_scale(dir, speed * dt), 0.0f, OPX_NO_STEP_LIMIT);
}

static void draw(OpxiumEngine* engine, float dt, void* userData) {
    (void)dt;
    Game* game = userData;   // the engine has already drawn the tiles
    opx_art_draw(engine, &game->picture, vec3(game->player.x, game->player.y + 1.5f, 0), false);
}

static void ui(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    (void)engine; (void)input; (void)dt; (void)userData;
    OPX_UI_SCREEN(OPX_UI_TOP_LEFT) {
        opx_ui_text("WASD / arrows to move, Esc to quit");
    }
}

int main(void) {
    static Game game;
    return opx_game_run(&(OPXGame){
        .data        = &game,
        .start       = start,
        .update      = update,
        .fixedUpdate = fixed_update,
        .draw        = draw,
        .ui          = ui,
    });
}
```

The key idea is the `Game` struct: you create it in `main`, pass `&game` as `.data`, and every function gets it back. That is how your data and the engine's loop connect. It is `static` so that it starts out all zero. In a bigger game these functions move into files under `scripts/` and `ui/`; the [tutorial](https://gbudjeakp.github.io/Opxium/tutorial.html) does it that way.

## Where to go next

- Add an enemy that chases the player: call `opx_path_find` from your fixed update, or make enemies ECS entities with a follow system. `examples/demo/scripts/demo.c` does this.
- Add sound: `opx_sound_create_tone` for a quick beep, or put a file in `audio/sfx/` and load it with `opx_assets_sound`.
- Use real art: put an Aseprite file, a GIF or a PNG in `assets/sprites/` and swap `opx_assets_pixels` for [`opx_assets_art`](https://gbudjeakp.github.io/Opxium/#art).
- Draw the level yourself instead of generating it: give it `.rows` and a `.legend`. See [Levels in C](https://gbudjeakp.github.io/Opxium/#levels).
- Make it a platformer: slopes, ladders and moving platforms are in [Gravity modes](https://gbudjeakp.github.io/Opxium/#gravity), and `make features` shows them.
- Throw things, add trigger areas or a dash: see [Movers](https://gbudjeakp.github.io/Opxium/#movers). Shake the camera with `opx_camera_shake(engine, 0.5f)`.
- Add a pause menu: `OPX_UI_DIALOG("Paused") { ... }` with [ready-made controls](https://gbudjeakp.github.io/Opxium/#widgets), or [menu screens](https://gbudjeakp.github.io/Opxium/#widgets-menus) that open over each other. `opx_pause(engine, true)` stops the game under it.
- Tell a story with choices: write it in a text file and show it with `opx_ui_story`. See [Stories and stats](https://gbudjeakp.github.io/Opxium/#story).
- Change the terrain: edit the `OPXTerrainParams` (seed, water level, height). See [World](https://gbudjeakp.github.io/Opxium/#world).
- Read the demo: `make demo` runs it, and its source in `examples/demo` shows the world, pathfinding and ECS together. `make tutorial` runs Coin Quest, which shows sprites, levels and gravity.
