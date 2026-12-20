# __NAME__

An Opxium game.

```bash
make run        # build and run (from this folder)
make live       # the same, and start again every time you save your C code
make share      # pack it in a zip for people who do not have Opxium
make art FILE=assets/sprites/hero.png   # show the frames in a picture, with their numbers
```

From the Opxium engine folder, `make run` and `make live` use the most recently created project.

While the game runs, saving art, a shader or a level file changes it at once.

## Folders

The engine requires all of these (a missing one is reported at startup):

| Folder | Put here |
|--------|----------|
| `assets/` | `sprites/` (characters, items), `tilesets/` (tile sheets), `shaders/` (`.frag` files, compiled by `make`), `tilemaps/` (map JSON), `fonts/` |
| `audio/` | music and sound effects |
| `input/` | `controls.json` action map |
| `scenes/` | levels kept in files: the text of a level, or `<name>.json`. Levels written in C need nothing here |
| `scripts/` | gameplay C code (compiled automatically) |
| `ui/` | UI layout C code and themes (compiled automatically) |
| `config/` | `game.json` (title, window size, fullscreen, hotReload, validation) |

`saves/` appears once the game saves something. It is git-ignored; delete it to start fresh.

`main.c` is the entry point. Docs: [levels](https://gbudjeakp.github.io/Opxium/#scenes), [art](https://gbudjeakp.github.io/Opxium/#art), [shaders](https://gbudjeakp.github.io/Opxium/#shaders), [project folders](https://gbudjeakp.github.io/Opxium/#project-structure)
