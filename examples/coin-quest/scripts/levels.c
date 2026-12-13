#include "scripts/game.h"
#include <stdlib.h>

// The two levels. The tower is drawn with text; the island is made by the engine's terrain
// generator and filled with coins by the code below.

// Frame numbers in assets/tilesets/tiles.png (`make art FILE=... CELL=18x18` shows them all)
enum {
    TILE_DIRT      = 4,
    TILE_GRASS_TOP = 22,  // grass over dirt: for side view
    TILE_STONE     = 24,
    TILE_GREEN     = 38,  // flat green: grass seen from above
    TILE_PLATFORM  = 49,  // wooden planks: one-way platforms
    TILE_SPIKES    = 68,  // harmful to touch
    TILE_WATER     = 73,
};

// ── Tower (side view) ─────────────────────────────────────────────────────────
// Change the picture, save, run: the level changes.

static const OPXLevel TOWER = {
    .mode       = OPX_SCENE_SIDEVIEW_2D,
    .tiles      = "tilesets/tiles.png",
    .tileW      = 18,
    .tileH      = 18,
    .zoom       = 3,
    .background = {120, 190, 235},
    .legend = {
        {'#', .tile = TILE_DIRT, .top = TILE_GRASS_TOP, .flags = OPX_TILE_BLOCKED},
        {'=', .tile = TILE_PLATFORM, .flags = OPX_TILE_ONEWAY},   // jump up through it, stand on it
        {'^', .tile = TILE_SPIKES, .flags = OPX_TILE_HAZARD},     // sends the player back to the start
        {'o', .spawn = "coin"},
        {'P', .spawn = "player"},
        {'F', .spawn = "flag"},
    },
    .rows = {
        "............................................................",
        "............................................................",
        "............................................................",
        "............................................................",
        "............................................................",
        "............................................................",
        "............................................................",
        "...................................oo.......................",
        "........................o.o.o.....====......................",
        ".......................======...............................",
        "...............................oo...........oo..........o.F.",
        "...................oo.........====.....oo..====.....o.######",
        "........o.o.o.............##.....................o.##.######",
        "...P......................##.....^^.............##.##.######",
        "##################...#################....##################",
        "##################...#################....##################",
    },
};

// ── Island (2.5D) ─────────────────────────────────────────────────────────────

#define ISLAND_COINS 12

static uint16_t picture_of(uint16_t terrain) {
    switch (terrain) {
        case OPX_TERRAIN_WATER: return TILE_WATER;
        case OPX_TERRAIN_SAND:  return TILE_DIRT;
        case OPX_TERRAIN_GRASS: return TILE_GREEN;
        default:                return TILE_STONE;   // rock and snow become stone
    }
}

// The low grass nearest the middle of the map
static OPXTileCoord find_start(const OPXTilemap* map) {
    OPXTileCoord start = {map->width / 2, map->height / 2};
    float best = 1e9f;
    for (int y = 1; y < map->height - 1; y++) {
        for (int x = 1; x < map->width - 1; x++) {
            const OPXTile* t = opx_tilemap_at(map, x, y);
            if (t->height != 0 || (t->flags & OPX_TILE_BLOCKED) || t->id != TILE_GREEN) continue;
            float dx = (float)x - (float)map->width * 0.5f, dy = (float)y - (float)map->height * 0.5f;
            if (dx * dx + dy * dy < best) {
                best  = dx * dx + dy * dy;
                start = (OPXTileCoord){x, y};
            }
        }
    }
    return start;
}

static bool too_close(const OPXScene* scene, OPXTileCoord c) {
    for (int i = 0; i < scene->entityCount; i++)
        if (abs(scene->entities[i].tileX - c.x) + abs(scene->entities[i].tileY - c.y) < 4) return true;
    return false;
}

// The engine calls this when the island is about to start, with an empty map of the size below
static void build_island(OPXScene* scene, void* userData) {
    (void)userData;
    OPXTilemap* map = &scene->map;

    OPXTerrainParams params = opx_terrain_default_params();
    params.seed      = 11;   // another number, another island
    params.scale     = 9.0f;
    params.maxHeight = 4;
    opx_terrain_generate(map, &params);
    for (int i = 0; i < map->width * map->height; i++) map->tiles[i].id = picture_of(map->tiles[i].id);

    // Walk outwards from the start, one step at a time, to find every tile the hero can get to.
    // `reach` lists them, nearest first.
    size_t tiles = (size_t)map->width * (size_t)map->height;
    OPXTileCoord* reach = malloc(tiles * sizeof(OPXTileCoord));
    bool* seen = calloc(tiles, sizeof(bool));
    if (reach && seen) {
        OPXTileCoord start = find_start(map);
        int count = 0;
        reach[count++] = start;
        seen[start.y * map->width + start.x] = true;
        for (int i = 0; i < count; i++) {
            const OPXTileCoord c = reach[i];
            const OPXTileCoord next[4] = {{c.x + 1, c.y}, {c.x - 1, c.y}, {c.x, c.y + 1}, {c.x, c.y - 1}};
            for (int k = 0; k < 4; k++) {
                if (!opx_tilemap_can_step(map, c, next[k], 1.0f) || seen[next[k].y * map->width + next[k].x]) continue;
                seen[next[k].y * map->width + next[k].x] = true;
                reach[count++] = next[k];
            }
        }

        // The flag goes as far away as possible, the coins anywhere that is not next to something else
        opx_scene_add(scene, "player", start.x, start.y);
        opx_scene_add(scene, "flag", reach[count - 1].x, reach[count - 1].y);
        uint32_t random = 2024;
        for (int tries = 0, coins = 0; tries < 5000 && coins < ISLAND_COINS; tries++) {
            random = random * 1664525u + 1013904223u;
            OPXTileCoord c = reach[(random >> 8) % (uint32_t)count];
            if (too_close(scene, c)) continue;
            opx_scene_add(scene, "coin", c.x, c.y);
            coins++;
        }
    }
    free(reach);
    free(seen);
}

static const OPXLevel ISLAND = {
    .mode       = OPX_SCENE_TOPDOWN_25D,
    .tiles      = "tilesets/tiles.png",
    .tileW      = 18,
    .tileH      = 18,
    .width      = 36,
    .height     = 24,
    .build      = build_island,
    .zoom       = 3,
    .background = {35, 56, 84},
};

void levels_register(OpxiumEngine* engine) {
    opx_level_register(engine, "island", &ISLAND, NULL);
    opx_level_register(engine, "tower", &TOWER, NULL);
}
