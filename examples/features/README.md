# Features

One small program that shows the parts of the engine Coin Quest does not use. Run it with
`make features` from the engine folder.

| Page | What to look at | Code |
|------|-----------------|------|
| Movement | slopes, ladders, moving platforms, tile raycasts (the laser), 2D shapes (the crates) | `scripts/movement.c` |
| Worlds | caves, rooms, rivers and biomes; picking a tile, finding a path, smoothing it, line of sight | `scripts/worlds.c` |
| Menu (F1) | changing controls, typing a name, saving | `ui/hud.c`, `scripts/features.c` |

Tab changes page, R makes a new world, F11 goes fullscreen. Saves go to `saves/` in this folder.
