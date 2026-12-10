---
title: World (tilemap, terrain, pathfinding)
nav_order: 9
---

# World

Everything a 2.5D level needs on the CPU side: a tile grid with heights, procedural terrain, tile collision and A* pathfinding. None of it depends on rendering, so it can be unit-tested and used for servers or tools. Headers: [tilemap.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/tilemap.h), [terrain.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/terrain.h), [pathfinding.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/pathfinding.h).

## Tilemap

A row-major grid of `OPXTile`:

| Field | Meaning |
|-------|---------|
| `id` | Game-defined: which sprite or material this tile uses |
| `height` | Elevation in whole levels. This is the "2.5D" dimension |
| `flags` | Bit flags. `OPX_TILE_BLOCKED` makes the tile impassable |

```c
OPXTilemap map;
opx_tilemap_create(&map, 64, 64, 1.0f);      // width, height, world units per tile
OPXTile* t = opx_tilemap_at(&map, 10, 4);    // NULL when out of bounds
t->height = 2;

OPXTileCoord tile = opx_tilemap_world_to_tile(&map, vec2(10.4f, 4.9f));
Vec2 centre = opx_tilemap_tile_center(&map, tile);
opx_tilemap_destroy(&map);
```

World space has x to the right and y down, matching screen space, with tile (0, 0) at the origin.

### Saving and loading

Maps are JSON and live in `assets/` (by convention `assets/tilemaps/`):

```json
{ "width": 2, "height": 2, "tileSize": 1.0,
  "ids": [1, 2, 3, 4], "heights": [0, 1, 2, 3], "flags": [0, 1, 0, 0] }
```

```c
opx_tilemap_load(&map, &engine->project, "tilemaps/level1.json");
opx_tilemap_save(&map, &engine->project, "tilemaps/level1.json"); // folder must exist
```

## Terrain generation

```c
OPXTerrainParams p = opx_terrain_default_params();
p.seed = 1234;
opx_terrain_generate(&map, &p);
```

The generator layers value noise (fractal, `octaves` of it), optionally pulls the edges down to form an island, and sorts each tile into a band. The same parameters always give the same map on every platform.

| Parameter | Effect |
|-----------|--------|
| `seed` | Different seed, different map |
| `scale` | Feature size in tiles; larger is smoother |
| `octaves`, `persistence` | Amount and weight of fine detail |
| `waterLevel` | 0 to 1; elevations below it become water |
| `edgeFalloff` | 0 to 1; how strongly edges sink, making islands |
| `maxHeight` | Tallest land height in levels |

Output ids: `OPX_TERRAIN_WATER`, `SAND`, `GRASS`, `ROCK`, `SNOW`. Water has height 0 and is `OPX_TILE_BLOCKED`. Land height rises with elevation up to `maxHeight`. You can edit the result afterwards, for example to place buildings or carve paths.

## Tile collision

```c
// Can an agent walk from one tile to the next? (blocked, bounds and height difference)
bool ok = opx_tilemap_can_step(&map, from, to, 1.0f);

// Move a box through the map, sliding along walls and ledges
Vec2 pos = opx_tilemap_move_box(&map, pos, vec2(0.3f, 0.3f), velocity * dt,
                                groundHeight, 1.0f);
```

`opx_tilemap_move_box` resolves X and Y separately so a character slides along walls instead of sticking. A tile stops the box if it is blocked, outside the map, or higher than `groundHeight + maxStep`; pass `OPX_NO_STEP_LIMIT` to ignore heights. Large moves are sub-stepped so fast boxes cannot tunnel through thin walls.

This is separate from the 3D [physics](physics) world, which suits dynamic objects. Use tile collision for characters on the grid.

## Pathfinding

```c
OPXTileCoord path[256];
int n = opx_path_find(&map, start, goal, NULL, path, 256);
// n > 0: tiles from start to goal inclusive;  0: no route;  -1: route longer than capacity
```

A* with a binary heap. Pass `OPXPathOptions` to change behaviour:

| Option | Default | Effect |
|--------|---------|--------|
| `allowDiagonal` | `true` | 8-way movement. Diagonals never cut through the corner of a blocked tile |
| `maxStep` | `1` | Largest height difference allowed between adjacent tiles |
| `heightCost` | `0.5` | Extra cost per level climbed or descended, so routes prefer flat ground |

Steps use the same rule as `opx_tilemap_can_step`, so a path is always walkable by a character using the same `maxStep`. Straight steps cost 1 and diagonals cost about 1.41. A call allocates working memory proportional to the map size, so cache long-lived routes instead of recomputing every frame.

## Fixed timestep

Movement and AI should not depend on frame rate. Register a fixed update callback:

```c
opxium_engine_set_fixed_update_callback(&engine, game_fixed_update, &state);
```

It runs zero or more times per frame with a constant `dt` (`config.fixedTimestep`, default `1/60`), right before the physics step, which now uses the same step. If a frame takes so long that more than 5 steps are owed, the backlog is dropped rather than letting the game spiral. The per-frame update callback still runs once per frame with the real frame time.

## Demo

`examples/demo` generates an island, draws it as a minimap, and walks a marker to wherever you click using `opx_path_find` and a fixed-update callback. Press `R` for a new island.
