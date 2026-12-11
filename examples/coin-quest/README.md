Coin Quest is the game built in the [Opxium tutorial](https://gbudjeakp.github.io/Opxium/tutorial.html).
It is one project with two levels that show both ways Opxium can run a game:

| Scene | Mode | What it shows |
|-------|------|---------------|
| `island` | `topdown25d` | a top-down map with height: walk, jump up ledges, land |
| `tower` | `sideview2d` | a side-view level with gravity, one-way platforms and pits |

Collect coins, then touch the flag to travel to the other level.

```bash
make run        # build and run (from this folder)
```

From the Opxium engine folder, `make tutorial` does the same.

## Where things are

| File | What it does |
|------|--------------|
| `main.c` | starts the engine and hands it the game's functions |
| `scripts/game.c` | assets, entities, input, animation, coins and the flag |
| `scripts/island.c` | hero movement in the 2.5D scene (`OPXBody25`) |
| `scripts/tower.c` | hero movement in the side-view scene (`OPXPlatformBody`) |
| `ui/hud.c` | the score panel, drawn with Clay |
| `scenes/*.json` | one file per level: mode, map, tileset, entities |
| `assets/tilemaps/*.json` | the maps, made by `tools/coin_quest_maps.c` in the engine folder |
| `input/controls.json` | which keys do what |

To change a level, edit `tools/coin_quest_maps.c` (the tower is ASCII art) and run
`make tutorial-maps` in the engine folder.

## Art and sound

Kenney's CC0 packs *Pixel Platformer* and *Digital Audio* (https://kenney.nl). The license files
are next to the assets. See `CREDITS.md` in the engine folder.
