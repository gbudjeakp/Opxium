// Generates the maps and scenes for the coin-quest example from code:
//
//   island  a 2.5D map made by the engine's terrain generator (seeded, so it is always the same)
//   tower   a side-view platformer level drawn as ASCII art in this file
//
// Run it with `make tutorial-maps` from the engine folder. The generated files are committed, so
// you only need to run it after changing this file.

#include "opxium/opxium.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OUT "examples/coin-quest"

// Frame numbers in assets/tilesets/tiles.png (20 tiles per row, 18 px each)
enum {
    TILE_GRASS_TOP = 22,  // grass over dirt: for side view
    TILE_DIRT      = 4,
    TILE_PLATFORM  = 49,  // wooden planks: one-way platforms
    TILE_GREEN     = 38,  // flat green: grass seen from above
    TILE_WATER     = 73,
    TILE_STONE     = 24,
    TILE_SPIKES    = 68,  // harmful to touch
};

// ── Helpers ───────────────────────────────────────────────────────────────────

static void write_text(const char* path, const char* text) {
    FILE* f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "Cannot write %s (run from the engine folder)\n", path); exit(1); }
    fputs(text, f);
    fputc('\n', f);
    fclose(f);
    printf("wrote %s\n", path);
}

static cJSON* entity(const char* type, int tx, int ty) {
    cJSON* e = cJSON_CreateObject();
    cJSON_AddStringToObject(e, "type", type);
    cJSON* tile = cJSON_AddArrayToObject(e, "tile");
    cJSON_AddItemToArray(tile, cJSON_CreateNumber(tx));
    cJSON_AddItemToArray(tile, cJSON_CreateNumber(ty));
    return e;
}

static void write_scene(const char* name, const char* mode, const char* tilemap, int zoom,
                        const int* background, cJSON* entities) {
    cJSON* scene = cJSON_CreateObject();
    cJSON_AddStringToObject(scene, "mode", mode);
    cJSON_AddStringToObject(scene, "tilemap", tilemap);

    cJSON* tileset = cJSON_AddObjectToObject(scene, "tileset");
    cJSON_AddStringToObject(tileset, "texture", "tilesets/tiles.png");
    cJSON_AddNumberToObject(tileset, "tileW", 18);
    cJSON_AddNumberToObject(tileset, "tileH", 18);

    cJSON* camera = cJSON_AddObjectToObject(scene, "camera");
    cJSON_AddNumberToObject(camera, "zoom", zoom);
    cJSON_AddNumberToObject(camera, "heightScale", 9);

    cJSON* bg = cJSON_AddArrayToObject(scene, "background");
    for (int i = 0; i < 3; i++) cJSON_AddItemToArray(bg, cJSON_CreateNumber(background[i]));
    cJSON_AddItemToObject(scene, "entities", entities);

    char path[256];
    snprintf(path, sizeof(path), OUT "/scenes/%s.json", name);
    char* text = cJSON_Print(scene);
    write_text(path, text);
    cJSON_free(text);
    cJSON_Delete(scene);
}

// ── Island (2.5D) ─────────────────────────────────────────────────────────────

#define ISLAND_W 36
#define ISLAND_H 24

static int island_frame(const OPXTile* t) {
    switch (t->id) {
        case OPX_TERRAIN_WATER: return TILE_WATER;
        case OPX_TERRAIN_SAND:  return TILE_DIRT;
        case OPX_TERRAIN_GRASS: return TILE_GREEN;
        default:                return TILE_STONE;   // rock and snow become stone
    }
}

static void make_island(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, ISLAND_W, ISLAND_H, 18.0f);

    OPXTerrainParams params = opx_terrain_default_params();
    params.seed      = 11;
    params.scale     = 9.0f;
    params.maxHeight = 4;
    opx_terrain_generate(&map, &params);
    for (int i = 0; i < map.width * map.height; i++) map.tiles[i].id = (uint16_t)island_frame(&map.tiles[i]);

    // Start on the flat ground nearest the middle of the map
    OPXTileCoord start = {-1, -1};
    float best = 1e9f;
    for (int y = 1; y < map.height - 1; y++) {
        for (int x = 1; x < map.width - 1; x++) {
            const OPXTile* t = opx_tilemap_at(&map, x, y);
            if (t->height != 0 || (t->flags & OPX_TILE_BLOCKED) || t->id != TILE_GREEN) continue;
            float dx = (float)x - map.width * 0.5f, dy = (float)y - map.height * 0.5f;
            if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; start = (OPXTileCoord){x, y}; }
        }
    }
    if (start.x < 0) { fprintf(stderr, "No land found for the island\n"); exit(1); }

    // Flood fill from the start: coins and the flag only go where a jump can reach
    int* dist = malloc(sizeof(int) * (size_t)map.width * (size_t)map.height);
    OPXTileCoord* queue = malloc(sizeof(OPXTileCoord) * (size_t)map.width * (size_t)map.height);
    for (int i = 0; i < map.width * map.height; i++) dist[i] = -1;
    int head = 0, tail = 0;
    queue[tail++] = start;
    dist[start.y * map.width + start.x] = 0;
    while (head < tail) {
        OPXTileCoord c = queue[head++];
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; k++) {
            OPXTileCoord n = {c.x + dx[k], c.y + dy[k]};
            if (!opx_tilemap_can_step(&map, c, n, 1.0f) || dist[n.y * map.width + n.x] >= 0) continue;
            dist[n.y * map.width + n.x] = dist[c.y * map.width + c.x] + 1;
            queue[tail++] = n;
        }
    }

    cJSON* entities = cJSON_CreateArray();
    cJSON_AddItemToArray(entities, entity("player", start.x, start.y));

    // The flag goes on the farthest reachable tile, coins on a pseudo-random spread of the rest
    OPXTileCoord far = start;
    int farDist = 0;
    for (int i = 0; i < tail; i++)
        if (dist[queue[i].y * map.width + queue[i].x] > farDist) {
            farDist = dist[queue[i].y * map.width + queue[i].x];
            far = queue[i];
        }
    cJSON_AddItemToArray(entities, entity("flag", far.x, far.y));

    unsigned int seed = 2024;
    int coins = 0;
    for (int tries = 0; tries < 5000 && coins < 12; tries++) {
        seed = seed * 1664525u + 1013904223u;
        OPXTileCoord c = queue[(seed >> 8) % (unsigned int)tail];
        int d = dist[c.y * map.width + c.x];
        bool taken = (c.x == start.x && c.y == start.y) || (c.x == far.x && c.y == far.y) || d < 3;
        for (int i = 2; i < cJSON_GetArraySize(entities) && !taken; i++) {
            const cJSON* tile = cJSON_GetObjectItem(cJSON_GetArrayItem(entities, i), "tile");
            int ex = (int)cJSON_GetArrayItem(tile, 0)->valuedouble, ey = (int)cJSON_GetArrayItem(tile, 1)->valuedouble;
            if (abs(ex - c.x) + abs(ey - c.y) < 4) taken = true;   // keep coins spread out
        }
        if (taken) continue;
        cJSON_AddItemToArray(entities, entity("coin", c.x, c.y));
        coins++;
    }
    printf("island: start (%d,%d), flag (%d,%d), %d coins\n", start.x, start.y, far.x, far.y, coins);

    opx_tilemap_save(&map, &(OPXProject){.root = OUT}, "tilemaps/island.json");
    int sky[3] = {35, 56, 84};
    write_scene("island", "topdown25d", "tilemaps/island.json", 3, sky, entities);

    free(dist);
    free(queue);
    opx_tilemap_destroy(&map);
}

// ── Tower (side view) ─────────────────────────────────────────────────────────
//
//   #  solid ground      =  one-way platform (jump up through it, stand on it)
//   o  coin              P  where the player starts        F  the flag
//   ^  spikes: touching them sends the player back to the start
//   .  empty
//
// Change the picture, run `make tutorial-maps`, and the level changes.

#define TOWER_W 60
#define TOWER_H 16

static const char* const TOWER[TOWER_H] = {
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
};

static void make_tower(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, TOWER_W, TOWER_H, 18.0f);
    cJSON* entities = cJSON_CreateArray();

    for (int y = 0; y < TOWER_H; y++) {
        if ((int)strlen(TOWER[y]) != TOWER_W) {
            fprintf(stderr, "TOWER row %d is %d characters wide, expected %d\n", y, (int)strlen(TOWER[y]), TOWER_W);
            exit(1);
        }
        for (int x = 0; x < TOWER_W; x++) {
            OPXTile* tile = opx_tilemap_at(&map, x, y);
            char c = TOWER[y][x];
            switch (c) {
                case '#':
                    // Grass on top of the ground, plain dirt under it
                    tile->id = (y > 0 && TOWER[y - 1][x] == '#') ? TILE_DIRT : TILE_GRASS_TOP;
                    tile->flags = OPX_TILE_BLOCKED;
                    break;
                case '=':
                    tile->id = TILE_PLATFORM;
                    tile->flags = OPX_TILE_ONEWAY;
                    break;
                case '^':
                    tile->id = TILE_SPIKES;
                    tile->flags = OPX_TILE_HAZARD;
                    break;
                case 'o': cJSON_AddItemToArray(entities, entity("coin", x, y)); break;
                case 'P': cJSON_AddItemToArray(entities, entity("player", x, y)); break;
                case 'F': cJSON_AddItemToArray(entities, entity("flag", x, y)); break;
                default: break;
            }
        }
    }
    // Tiles we did not set above are empty air
    for (int i = 0; i < map.width * map.height; i++)
        if (map.tiles[i].id == 0 && map.tiles[i].flags == 0) map.tiles[i].id = OPX_TILE_NONE;

    opx_tilemap_save(&map, &(OPXProject){.root = OUT}, "tilemaps/tower.json");
    int sky[3] = {120, 190, 235};
    write_scene("tower", "sideview2d", "tilemaps/tower.json", 3, sky, entities);
    opx_tilemap_destroy(&map);
}

int main(void) {
    make_island();
    make_tower();
    return 0;
}
