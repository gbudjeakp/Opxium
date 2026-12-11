---
title: Project structure
nav_order: 3
---

# Project structure

Every Opxium game follows the same folder layout. The engine looks for things in fixed places, so any Opxium project is immediately familiar and tools can rely on it. If a standard folder is missing, `opxium_engine_init` stops with `OPXIUM_ERROR_PROJECT_INVALID` and lists what is absent:

```
[Opxium Project] Missing folder: input/
[Opxium Project] '.' does not follow the Opxium project layout (1 folder(s) missing).
                 Create them, or start a new project with `make project <name>`.
```

## The layout

```
mygame/
  Makefile            includes the engine's mk/game.mk
  main.c              entry point
  assets/             textures, sprites, fonts, tilemaps
    textures/  sprites/  fonts/
  audio/              music and sound effects
    music/  sfx/
  input/              controls.json action map
  scenes/             scene and level data
  scripts/            gameplay C code, compiled automatically
  ui/                 UI layout C code and themes, compiled automatically
  config/             game.json (title, window size, validation)
```

| Folder | Kind | Rule |
|--------|------|------|
| `assets/` | data | Anything visual. Sub-folders by type. |
| `audio/` | data | `music/` for long streamed tracks, `sfx/` for short effects. |
| `input/` | data | [`controls.json`](input) maps action names to keys, mouse buttons and gamepad buttons. |
| `scenes/` | data | Reserved for scene and level files. |
| `scripts/` | code | Every `*.c` under it is compiled and linked. |
| `ui/` | code | Every `*.c` under it is compiled and linked. Declare Clay layouts here. |
| `config/` | data | `game.json`: `title`, `width`, `height`, `validation`. All optional. |

`main.c` is the only source file at the project root.

## Create a project

```bash
make project my-game              # creates projects/my-game and makes it the active project
make run                          # runs it
```

From the engine folder, `make run` runs the active project: the last one you created, or the built-in empty starter if you have not made one. Useful variations:

```bash
make project NAME=my-game DIR=~/games   # create it somewhere else
make run PROJECT=~/games/my-game        # run a specific project once
cd projects/my-game && make run         # run from inside the project
```

`projects/` and the active-project marker (`.opxium-project`) are git-ignored, so engine updates never touch your games. Give each game its own git repository (`git init` inside it), or move it out of `projects/` and pass `PROJECT=` / run it from its folder.

The scaffold comes from `templates/project`, which also is the empty starter, so what you run first is exactly what `make project` copies. It has the full folder layout, a `main.c`, a quit action, and a small screen of hints. The generated `Makefile` has two lines. `OPXIUM_DIR` points at your engine checkout and can be overridden: `make OPXIUM_DIR=/other/Opxium`.

```make
OPXIUM_DIR ?= /path/to/Opxium
include $(OPXIUM_DIR)/mk/game.mk
```

`mk/game.mk` builds the engine library if needed, compiles `main.c`, `scripts/` and `ui/`, links everything and provides `make`, `make run` and `make clean`.

## Finding files from code

Use the project API instead of building paths by hand ([project.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/project.h)):

```c
char path[OPX_PATH_MAX];
if (opx_project_resolve(&engine->project, OPX_DIR_AUDIO, "sfx/jump.wav", path, sizeof(path))) {
    opx_sound_load(engine->audio, path, false);
}
```

`opx_project_resolve` joins `<project>/<folder>/<relative>` and rejects absolute paths, backslashes and `..` segments, so content cannot reach outside its folder. `opx_project_read_file` reads a file from a standard folder into a string.

## Running

The project root is `config.projectRoot` (default `"."`), so run the game from its own folder. `make run` does this. The window title and size come from `config/game.json` and override the values in `OpxiumConfig`.

## Engine resources versus game assets

The engine's own files (UI shaders, default font) stay in the engine repo under `build/shaders/` and `resources/`. They are found through `opx_engine_resource_path`, which uses `$OPXIUM_ROOT` when set and otherwise the directory the engine was built in. Game assets always live in the project.

## Engine repository layout

```
include/opxium/   public headers
src/              engine source, one folder per module (core, platform, renderer, input, audio, ecs, physics, ui)
shaders/          engine GLSL
resources/        engine runtime files (default font)
vendor/           single-header third-party libraries (clay, miniaudio, stb_truetype, cJSON)
mk/               shared make rules (platform.mk, game.mk)
templates/project the empty starter that `make run` runs first and `make project` copies
examples/demo     a feature showcase project (`make demo`)
tools/            new-project.sh (behind `make project`)
projects/         your games (git-ignored, created by `make project`)
tests/            unit tests (`make test`)
docs-src/         docs source (markdown); `make docs` builds it into docs/index.html
docs/             the built static docs site
```
