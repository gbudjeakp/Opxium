// Lesson 14: Putting it together
//
// A complete little game run in the terminal, using only what you have learned and a few
// engine modules: terrain generation, pathfinding and the fixed timestep.
//
//   1. Generate an island from a seed.
//   2. Draw it as text.
//   3. Place a hero, some coins and a flag.
//   4. Find a path with A* and walk it, one fixed step at a time, collecting coins.
//
// Run it:   make lesson N=14

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "opxium/opxium.h"

#define MAP_W 28
#define MAP_H 14
#define MAX_COINS 6

typedef struct {
    OPXTileCoord pos;
    bool         collected;
} Coin;

typedef struct {
    OPXTilemap   map;
    OPXTileCoord start, flag;
    Coin         coins[MAX_COINS];
    int          coinCount;
} Level;

// Which character shows a tile?
static char tile_char(const OPXTile* t) {
    if (t->flags & OPX_TILE_BLOCKED) return '~';     // water
    switch (t->id) {
        case OPX_TERRAIN_SAND:  return '.';
        case OPX_TERRAIN_GRASS: return t->height >= 2 ? '^' : '"';
        default:                return '#';
    }
}

// Looks at every tile and picks the walkable one closest to a wanted spot.
static bool nearest_land(const OPXTilemap* map, OPXTileCoord want, OPXTileCoord* out) {
    int best = 1 << 30;
    bool found = false;
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            if (opx_tilemap_is_blocked(map, x, y)) continue;
            int d = (x - want.x) * (x - want.x) + (y - want.y) * (y - want.y);
            if (d < best) { best = d; *out = (OPXTileCoord){x, y}; found = true; }
        }
    }
    return found;
}

static bool level_create(Level* level) {
    memset(level, 0, sizeof(*level));
    if (!opx_tilemap_create(&level->map, MAP_W, MAP_H, 1.0f)) return false;

    OPXTerrainParams params = opx_terrain_default_params();
    params.seed = 7;
    params.scale = 6.0f;
    params.maxHeight = 3;
    opx_terrain_generate(&level->map, &params);

    // Put things on land near fixed spots, so the result is the same every run.
    if (!nearest_land(&level->map, (OPXTileCoord){4, 7}, &level->start)) return false;
    if (!nearest_land(&level->map, (OPXTileCoord){23, 7}, &level->flag)) return false;

    OPXTileCoord wanted[MAX_COINS] = {{8, 4}, {11, 9}, {14, 6}, {17, 4}, {19, 9}, {21, 6}};
    for (int i = 0; i < MAX_COINS; i++) {
        if (nearest_land(&level->map, wanted[i], &level->coins[level->coinCount].pos))
            level->coinCount++;
    }
    return true;
}

static void level_print(const Level* level, OPXTileCoord hero) {
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            char c = tile_char(opx_tilemap_at(&level->map, x, y));
            for (int i = 0; i < level->coinCount; i++)
                if (!level->coins[i].collected && level->coins[i].pos.x == x && level->coins[i].pos.y == y) c = 'o';
            if (level->flag.x == x && level->flag.y == y) c = 'F';
            if (hero.x == x && hero.y == y) c = '@';
            putchar(c);
        }
        putchar('\n');
    }
}

int main(void) {
    Level level;
    if (!level_create(&level)) {
        printf("could not build the level\n");
        return 1;
    }

    printf("The island (@ hero, o coin, F flag, ~ water, . sand, \" grass, ^ hills, # rock)\n");
    level_print(&level, level.start);

    // Visit the coins in order, then the flag. Build one long route out of A* pieces.
    OPXTileCoord route[2048];
    int routeLength = 0;
    OPXTileCoord from = level.start;
    for (int stop = 0; stop <= level.coinCount; stop++) {
        OPXTileCoord to = stop < level.coinCount ? level.coins[stop].pos : level.flag;
        OPXTileCoord leg[512];
        int n = opx_path_find(&level.map, from, to, NULL, leg, 512);
        if (n <= 0) {
            printf("no path to stop %d, skipping it\n", stop);
            continue;
        }
        for (int i = (routeLength == 0 ? 0 : 1); i < n && routeLength < 2048; i++) route[routeLength++] = leg[i];
        from = to;
    }
    if (routeLength == 0) {
        printf("no route at all: try a different seed\n");
        opx_tilemap_destroy(&level.map);
        return 1;
    }
    printf("\nthe route is %d tiles long\n", routeLength);

    // Walk it with a fixed timestep, like a game loop: 8 tiles per second, 60 steps per second.
    float tilesPerSecond = 8.0f;
    float step = 1.0f / 60.0f;
    float progress = 0.0f;              // how far along the route, in tiles
    int steps = 0, collected = 0;
    OPXTileCoord hero = route[0];

    while ((int)progress < routeLength - 1) {
        progress += tilesPerSecond * step;
        steps++;
        hero = route[(int)progress];
        for (int i = 0; i < level.coinCount; i++) {
            Coin* c = &level.coins[i];
            if (!c->collected && c->pos.x == hero.x && c->pos.y == hero.y) {
                c->collected = true;
                collected++;
                printf("step %3d (%.2f s): collected coin %d at (%d, %d)\n", steps, steps * step, collected, hero.x, hero.y);
            }
        }
    }
    printf("reached the flag at (%d, %d) after %d steps (%.2f seconds)\n", hero.x, hero.y, steps, steps * step);
    printf("coins collected: %d of %d\n\n", collected, level.coinCount);

    level_print(&level, hero);

    opx_tilemap_destroy(&level.map);
    return 0;
}

// Your turn: this program is yours now.
//   1. Change params.seed to get a different island (try 1, 2, 3...).
//   2. Make the hero faster or slower with tilesPerSecond.
//   3. Add a "gem" worth more points and print a final score.
//   4. Stretch goal: turn the printing into a real window. That is exactly what the
//      Opxium tutorial does with sprites instead of characters.
