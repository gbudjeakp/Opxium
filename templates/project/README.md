# __NAME__

An Opxium game.

```bash
make run        # build and run (from this folder)
```

Or, from the Opxium engine folder, `make run` runs the most recently created project.

## Folders

The engine requires all of these (a missing one is reported at startup):

| Folder | Put here |
|--------|----------|
| `assets/` | `sprites/` (characters, items), `tilesets/` (tile sheets), `tilemaps/` (map JSON), `fonts/` |
| `audio/` | music and sound effects |
| `input/` | `controls.json` action map |
| `scenes/` | one `<name>.json` per level (tilemap, tileset, entities, music) |
| `scripts/` | gameplay C code (compiled automatically) |
| `ui/` | UI layout C code and themes (compiled automatically) |
| `config/` | `game.json` (title, window size, validation) |

`main.c` is the entry point. Docs: https://gbudjeakp.github.io/Opxium/project-structure
