# Features

One small program that shows the parts of the engine Coin Quest does not use. Run it with
`make features` from the engine folder.

| Page | What to look at | Code |
|------|-----------------|------|
| Movement | steep and gentle slopes, ladders, moving platforms, tile raycasts (the laser), 2D shapes (the crates) | `scripts/movement.c` |
| Worlds | caves, rooms, rivers and biomes; picking a tile, finding a path, smoothing it, line of sight | `scripts/worlds.c` |
| Heights | seen from above: a ladder, a lift, a ferry over water, sound with a place | `scripts/heights.c` |
| Crates | rigid bodies that turn and stack, friction, a raycast, a thud as loud as the hit | `scripts/crates.c` |
| Machines | a bridge and a car with hinges and motors, a wrecking ball on a chain, springs, glue that breaks, polygons | `scripts/crates.c` |
| Particles | rain that splashes, a fire that glows, smoke in the wind, sparks that bounce | `scripts/sparks.c` |
| Interface | a stretched frame, a list that scrolls, animated pictures, round corners, twelve languages | `ui/interface.c` |
| Toolkit | a level built with the tile tools and autotiled, running with weight, a bounce pad, balls that bounce, camera shake, a new level from a seed | `scripts/toolkit.c` |
| Widgets | every ready-made control: sliders, choices, ticks, switches, a text box, bars, a tooltip, messages and a dialog | `ui/widgets_page.c` |
| Story | a choice story from `assets/story/road.story` (edit it while it runs), stats with gear bonuses, levels, checks with their odds, tabs, tables and menu screens | `ui/story_page.c` |
| Menu (F1) | changing controls, typing a name, saving | `ui/hud.c`, `scripts/features.c` |

Tab changes page, R makes a new world or a new pile of crates, F11 goes fullscreen. Saves go to `saves/` in this folder.
