# __NAME__

An Opxium game. Build and run:

```bash
make run
```

Run from this directory. Folder layout (required by the engine):

| Folder | Put here |
|--------|----------|
| `assets/` | textures, sprites, fonts, tilemaps |
| `audio/` | music and sound effects |
| `input/` | `controls.json` action map |
| `scenes/` | scene and level data |
| `scripts/` | gameplay C code (compiled automatically) |
| `ui/` | UI layout C code and themes (compiled automatically) |
| `config/` | `game.json` (title, window size, validation) |

`main.c` in the project root is the entry point. Docs: https://gbudjeakp.github.io/Opxium/project-structure
