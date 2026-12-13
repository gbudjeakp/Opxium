// Unit tests for the cave, room, river and biome generators
#include "opxium/opxium.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

// How many open tiles can be reached from the first one, walking in four directions
static int reachable(const OPXTilemap* map, int* open) {
    int n = map->width * map->height, head = 0, tail = 0;
    int* queue = malloc((size_t)n * sizeof(int));
    char* seen = calloc((size_t)n, 1);
    *open = 0;
    for (int i = 0; i < n; i++) {
        if (map->tiles[i].flags & OPX_TILE_BLOCKED) continue;
        if ((*open)++ == 0) { queue[tail++] = i; seen[i] = 1; }
    }
    while (head < tail) {
        int i = queue[head++], x = i % map->width, y = i / map->width;
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int d = 0; d < 4; d++) {
            int m = (y + dy[d]) * map->width + x + dx[d];
            if (opx_tilemap_is_blocked(map, x + dx[d], y + dy[d]) || seen[m]) continue;
            seen[m] = 1;
            queue[tail++] = m;
        }
    }
    free(queue);
    free(seen);
    return tail;
}

static bool closed_edges(const OPXTilemap* map) {
    for (int x = 0; x < map->width; x++)
        if (!opx_tilemap_is_blocked(map, x, 0) || !opx_tilemap_is_blocked(map, x, map->height - 1)) return false;
    for (int y = 0; y < map->height; y++)
        if (!opx_tilemap_is_blocked(map, 0, y) || !opx_tilemap_is_blocked(map, map->width - 1, y)) return false;
    return true;
}

static bool same_map(const OPXTilemap* a, const OPXTilemap* b) {
    return memcmp(a->tiles, b->tiles, sizeof(OPXTile) * (size_t)a->width * (size_t)a->height) == 0;
}

static void test_caves(void) {
    OPXTilemap map, again;
    opx_tilemap_create(&map, 60, 40, 1.0f);
    opx_tilemap_create(&again, 60, 40, 1.0f);
    OPXCaveParams p = opx_cave_default_params();
    for (uint32_t seed = 1; seed <= 20; seed++) {
        p.seed = seed;
        int floor = opx_cave_generate(&map, &p), open;
        CHECK(reachable(&map, &open) == open);
        CHECK(open == floor && floor > 200);
        CHECK(closed_edges(&map));
    }
    opx_cave_generate(&again, &p);
    CHECK(same_map(&map, &again));
    p.seed++;
    opx_cave_generate(&again, &p);
    CHECK(!same_map(&map, &again));
    p.fill = 1.0f;
    CHECK(opx_cave_generate(&map, &p) == 0);

    OPXTilemap tiny;
    opx_tilemap_create(&tiny, 1, 1, 1.0f);
    CHECK(opx_cave_generate(&tiny, NULL) == 0);
    CHECK(opx_rooms_generate(&tiny, NULL, NULL, 0) == 0);
    opx_tilemap_destroy(&tiny);
    opx_tilemap_destroy(&map);
    opx_tilemap_destroy(&again);
}

static void test_rooms(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 60, 40, 1.0f);
    OPXRoomParams p = opx_rooms_default_params();
    OPXRoom rooms[64];
    for (uint32_t seed = 1; seed <= 20; seed++) {
        p.seed = seed;
        p.corridorWidth = 1 + (int)(seed % 3);
        int count = opx_rooms_generate(&map, &p, rooms, 64), open;
        CHECK(count >= 5 && count <= 64);
        CHECK(reachable(&map, &open) == open);
        CHECK(closed_edges(&map));
        for (int i = 0; i < count; i++) {
            CHECK(rooms[i].width >= p.minSize && rooms[i].width <= p.maxSize);
            CHECK(!opx_tilemap_is_blocked(&map, rooms[i].x, rooms[i].y));
            CHECK(!opx_tilemap_is_blocked(&map, rooms[i].x + rooms[i].width - 1, rooms[i].y + rooms[i].height - 1));
            for (int j = 0; j < i; j++)
                CHECK(rooms[i].x > rooms[j].x + rooms[j].width || rooms[j].x > rooms[i].x + rooms[i].width ||
                      rooms[i].y > rooms[j].y + rooms[j].height || rooms[j].y > rooms[i].y + rooms[i].height);
        }
    }
    p.minSize = 100;
    CHECK(opx_rooms_generate(&map, &p, rooms, 64) == 0);
    opx_tilemap_destroy(&map);
}

static void test_rivers(void) {
    OPXTilemap map, before;
    opx_tilemap_create(&map, 64, 64, 1.0f);
    opx_tilemap_create(&before, 64, 64, 1.0f);
    OPXTerrainParams t = opx_terrain_default_params();
    OPXRiverParams p = opx_rivers_default_params();
    int total = 0;
    for (uint32_t seed = 1; seed <= 20; seed++) {
        t.seed = p.seed = seed;
        opx_terrain_generate(&map, &t);
        opx_terrain_generate(&before, &t);
        p.count = 1;
        p.fordEvery = (int)(seed % 2) * 6;
        int made = opx_rivers_carve(&map, &p), river = 0, fords = 0;
        total += made;
        for (int i = 0; i < 64 * 64; i++) {
            CHECK(map.tiles[i].height <= before.tiles[i].height);   // only ever digs
            if (before.tiles[i].flags & OPX_TILE_BLOCKED) {
                CHECK(memcmp(&map.tiles[i], &before.tiles[i], sizeof(OPXTile)) == 0);
                continue;
            }
            bool water = (map.tiles[i].flags & OPX_TILE_BLOCKED) != 0;
            if (!water) continue;
            river++;
            // Water always has somewhere to go: a neighbour (or the map edge) no higher than it
            int x = i % 64, y = i / 64;
            bool flows = x == 0 || y == 0 || x == 63 || y == 63;
            const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
            for (int d = 0; d < 4 && !flows; d++) {
                int m = (y + dy[d]) * 64 + x + dx[d];
                bool wasSea = (before.tiles[m].flags & OPX_TILE_BLOCKED) != 0;
                flows = (wasSea || map.tiles[m].id == p.waterId || map.tiles[m].id == p.fordId) &&
                        map.tiles[m].height <= map.tiles[i].height;
            }
            CHECK(flows);
        }
        for (int i = 0; i < 64 * 64; i++)
            if (!(map.tiles[i].flags & OPX_TILE_BLOCKED) && map.tiles[i].id == p.fordId && before.tiles[i].id != p.fordId) fords++;
        if (made) CHECK(river > 0);
        if (p.fordEvery == 0) CHECK(fords == 0);
    }
    CHECK(total >= 15);
    p.minSource = 200;
    CHECK(opx_rivers_carve(&map, &p) == 0);   // no mountain that high
    opx_tilemap_destroy(&map);
    opx_tilemap_destroy(&before);
}

static void test_biomes(void) {
    OPXTilemap map, before;
    opx_tilemap_create(&map, 80, 80, 1.0f);
    opx_tilemap_create(&before, 80, 80, 1.0f);
    opx_terrain_generate(&map, NULL);
    opx_terrain_generate(&before, NULL);
    opx_biomes_apply(&map, NULL);
    int seen[8] = {0};
    for (int i = 0; i < 80 * 80; i++) {
        CHECK(map.tiles[i].height == before.tiles[i].height && map.tiles[i].flags == before.tiles[i].flags);
        if (map.tiles[i].flags & OPX_TILE_BLOCKED) CHECK(map.tiles[i].id == before.tiles[i].id);
        if (map.tiles[i].id < 8) seen[map.tiles[i].id]++;
    }
    CHECK(seen[OPX_TERRAIN_FOREST] > 0 && seen[OPX_TERRAIN_DESERT] > 0 && seen[OPX_TERRAIN_GRASS] > 0);

    // Own rules: first match wins
    const OPXBiomeRule rules[] = {{0, 2, 0, 1, 40}, {0, 255, 0, 1, 41}};
    OPXBiomeParams p = opx_biomes_default_params();
    p.rules = rules;
    p.ruleCount = 2;
    opx_biomes_apply(&map, &p);
    for (int i = 0; i < 80 * 80; i++)
        if (!(map.tiles[i].flags & OPX_TILE_BLOCKED)) CHECK(map.tiles[i].id == (map.tiles[i].height <= 2 ? 40 : 41));
    opx_tilemap_destroy(&map);
    opx_tilemap_destroy(&before);
}

int main(void) {
    test_caves();
    test_rooms();
    test_rivers();
    test_biomes();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
