Coin Quest is the game built in the [Opxium tutorial](https://gbudjeakp.github.io/Opxium/tutorial.html).
It is one project with two levels that show both ways Opxium can run a game:

| Level | Mode | What it shows |
|-------|------|---------------|
| `island` | `topdown25d` | a top-down map with height: walk, jump up ledges, land |
| `tower` | `sideview2d` | a side-view level with gravity, one-way platforms and pits |

Collect coins, then touch the flag to travel to the other level.

```bash
make run        # build and run (from this folder)
make live       # the same, and start again every time you save the code
```

From the Opxium engine folder, `make tutorial` does the same.

## Where things are

| File | What it does |
|------|--------------|
| `main.c` | starts the engine and hands it the game's functions |
| `scripts/game.c` | assets, entities, input, animation, coins and the flag |
| `scripts/levels.c` | the two levels: the tower is drawn with text, the island is generated |
| `scripts/island.c` | hero movement in the 2.5D scene (`OPXBody25`) |
| `scripts/tower.c` | hero movement in the side-view scene (`OPXPlatformBody`) |
| `ui/hud.c` | the score panel, drawn with Clay |
| `input/controls.json` | which keys do what |

To change the tower, edit the picture in `scripts/levels.c` and save. For another island, change
`params.seed` in the same file.

## Art and sound

Kenney's CC0 packs *Pixel Platformer* and *Digital Audio* (https://kenney.nl). The license files
are next to the assets. See `CREDITS.md` in the engine folder.
