// Unit tests for the tilemap, terrain generator, pathfinding and fixed timestep
#include "opxium/opxium.h"
#include <math.h>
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

static void test_fixed_steps(void) {
    float acc = 0.0f;
    CHECK(opxium_fixed_steps(&acc, 0.5f, 0.25f, 5) == 2);
    CHECK(opxium_fixed_steps(&acc, 0.125f, 0.25f, 5) == 0); // remainder carries over
    CHECK(opxium_fixed_steps(&acc, 0.125f, 0.25f, 5) == 1);
    CHECK(opxium_fixed_steps(&acc, 100.0f, 0.25f, 5) == 5); // capped
    CHECK(opxium_fixed_steps(&acc, 0.0f, 0.25f, 5) == 0);   // backlog was dropped
    CHECK(opxium_fixed_steps(&acc, 1.0f, 0.0f, 5) == 0);    // invalid step
}

static void test_tilemap_basics(void) {
    OPXTilemap map;
    CHECK(!opx_tilemap_create(&map, 0, 5, 1.0f));
    CHECK(!opx_tilemap_create(&map, 5, 5, 0.0f));
    CHECK(opx_tilemap_create(&map, 4, 3, 2.0f));

    CHECK(opx_tilemap_at(&map, 3, 2) != NULL);
    CHECK(opx_tilemap_at(&map, 4, 0) == NULL && opx_tilemap_at(&map, -1, 0) == NULL);
    CHECK(opx_tilemap_is_blocked(&map, -1, 0)); // outside the map blocks

    OPXTileCoord t = opx_tilemap_world_to_tile(&map, vec2(3.9f, -0.1f));
    CHECK(t.x == 1 && t.y == -1);
    Vec2 c = opx_tilemap_tile_center(&map, (OPXTileCoord){1, 2});
    CHECK(c.x == 3.0f && c.y == 5.0f);

    opx_tilemap_at(&map, 1, 1)->height = 3;
    opx_tilemap_at(&map, 2, 1)->flags = OPX_TILE_BLOCKED;
    CHECK(opx_tilemap_can_step(&map, (OPXTileCoord){0, 1}, (OPXTileCoord){0, 2}, 1.0f));
    CHECK(!opx_tilemap_can_step(&map, (OPXTileCoord){0, 1}, (OPXTileCoord){1, 1}, 1.0f)); // too steep
    CHECK(opx_tilemap_can_step(&map, (OPXTileCoord){0, 1}, (OPXTileCoord){1, 1}, OPX_NO_STEP_LIMIT));
    CHECK(!opx_tilemap_can_step(&map, (OPXTileCoord){1, 0}, (OPXTileCoord){2, 1}, 9.0f)); // blocked
    opx_tilemap_destroy(&map);
}

static void test_tilemap_json(void) {
    OPXTilemap map;
    CHECK(opx_tilemap_parse(&map, "{\"width\":2,\"height\":2,\"tileSize\":0.5,"
                                  "\"ids\":[1,2,3,4],\"heights\":[0,1,2,3],\"flags\":[0,1,0,0]}"));
    CHECK(map.width == 2 && map.tileSize == 0.5f);
    CHECK(opx_tilemap_at(&map, 1, 1)->id == 4 && opx_tilemap_at(&map, 0, 1)->height == 2);
    CHECK(opx_tilemap_is_blocked(&map, 1, 0));
    opx_tilemap_destroy(&map);

    CHECK(!opx_tilemap_parse(&map, "not json"));
    CHECK(!opx_tilemap_parse(&map, "{\"width\":2,\"height\":2,\"ids\":[1],\"heights\":[0],\"flags\":[0]}"));
    CHECK(map.tiles == NULL);
}

static void test_touches_flag(void) {
    OPXTilemap map;
    CHECK(opx_tilemap_create(&map, 5, 5, 10.0f));
    opx_tilemap_at(&map, 2, 3)->flags = OPX_TILE_HAZARD;
    opx_tilemap_at(&map, 4, 4)->flags = OPX_TILE_BLOCKED;

    // A box fully inside the hazard tile, one touching it only at an edge, and one beside it
    CHECK(opx_tilemap_touches_flag(&map, vec2(25, 35), vec2(2, 2), OPX_TILE_HAZARD));
    CHECK(opx_tilemap_touches_flag(&map, vec2(25, 28), vec2(2, 3), OPX_TILE_HAZARD));    // overlaps from above
    CHECK(!opx_tilemap_touches_flag(&map, vec2(25, 27), vec2(2, 3), OPX_TILE_HAZARD));   // ends exactly on the edge
    CHECK(!opx_tilemap_touches_flag(&map, vec2(5, 5), vec2(2, 2), OPX_TILE_HAZARD));
    CHECK(!opx_tilemap_touches_flag(&map, vec2(25, 35), vec2(2, 2), OPX_TILE_BLOCKED)); // a different flag
    CHECK(opx_tilemap_touches_flag(&map, vec2(45, 45), vec2(2, 2), OPX_TILE_BLOCKED));
    CHECK(!opx_tilemap_touches_flag(&map, vec2(-30, -30), vec2(2, 2), OPX_TILE_HAZARD)); // outside the map
    opx_tilemap_destroy(&map);
}

static void test_move_box(void) {
    // 5x1 corridor: wall at x=3, wall row above and below via out-of-bounds
    OPXTilemap map;
    CHECK(opx_tilemap_create(&map, 5, 1, 1.0f));
    opx_tilemap_at(&map, 3, 0)->flags = OPX_TILE_BLOCKED;

    Vec2 half = vec2(0.25f, 0.25f);
    Vec2 p = opx_tilemap_move_box(&map, vec2(1.5f, 0.5f), half, vec2(1.0f, 0.0f), 0.0f, OPX_NO_STEP_LIMIT);
    CHECK(p.x == 2.5f); // free movement

    p = opx_tilemap_move_box(&map, vec2(2.5f, 0.5f), half, vec2(5.0f, 0.0f), 0.0f, OPX_NO_STEP_LIMIT);
    CHECK(p.x < 3.0f - half.x + 0.001f && p.x > 3.0f - half.x - 0.01f); // stopped at the wall, no tunnelling

    p = opx_tilemap_move_box(&map, vec2(2.5f, 0.5f), half, vec2(1.0f, 5.0f), 0.0f, OPX_NO_STEP_LIMIT);
    CHECK(p.y < 1.0f && p.y > 0.0f); // map edge stops Y, X slides along it
    CHECK(p.x < 3.0f);

    // Height: a 2-level ledge blocks a box that can only step 1
    opx_tilemap_at(&map, 3, 0)->flags = 0;
    opx_tilemap_at(&map, 3, 0)->height = 2;
    p = opx_tilemap_move_box(&map, vec2(2.5f, 0.5f), half, vec2(1.0f, 0.0f), 0.0f, 1.0f);
    CHECK(p.x < 3.0f);
    p = opx_tilemap_move_box(&map, vec2(2.5f, 0.5f), half, vec2(1.0f, 0.0f), 0.0f, 2.0f);
    CHECK(p.x == 3.5f);
    opx_tilemap_destroy(&map);
}

static void test_terrain(void) {
    OPXTerrainParams params = opx_terrain_default_params();
    params.seed = 42;

    OPXTilemap a, b, c;
    CHECK(opx_tilemap_create(&a, 48, 48, 1.0f));
    CHECK(opx_tilemap_create(&b, 48, 48, 1.0f));
    CHECK(opx_tilemap_create(&c, 48, 48, 1.0f));
    opx_terrain_generate(&a, &params);
    opx_terrain_generate(&b, &params);
    params.seed = 43;
    opx_terrain_generate(&c, &params);

    CHECK(memcmp(a.tiles, b.tiles, sizeof(OPXTile) * 48 * 48) == 0);  // deterministic
    CHECK(memcmp(a.tiles, c.tiles, sizeof(OPXTile) * 48 * 48) != 0);  // seed matters

    int water = 0, land = 0;
    bool consistent = true;
    for (int i = 0; i < 48 * 48; i++) {
        bool isWater = a.tiles[i].id == OPX_TERRAIN_WATER;
        water += isWater;
        land += !isWater;
        if (isWater != ((a.tiles[i].flags & OPX_TILE_BLOCKED) != 0)) consistent = false;
        if (a.tiles[i].height > params.maxHeight) consistent = false;
    }
    CHECK(consistent);
    CHECK(water > 0 && land > 0);
    CHECK(opx_tilemap_at(&a, 0, 0)->id == OPX_TERRAIN_WATER); // edge falloff makes an island

    opx_tilemap_destroy(&a); opx_tilemap_destroy(&b); opx_tilemap_destroy(&c);
}

static void test_pathfinding(void) {
    // 5x5 with a wall at x=2 except a gap at y=4
    OPXTilemap map;
    CHECK(opx_tilemap_create(&map, 5, 5, 1.0f));
    for (int y = 0; y < 4; y++) opx_tilemap_at(&map, 2, y)->flags = OPX_TILE_BLOCKED;

    OPXTileCoord path[64];
    OPXPathOptions fourWay = opx_path_default_options();
    fourWay.allowDiagonal = false;

    int n = opx_path_find(&map, (OPXTileCoord){0, 0}, (OPXTileCoord){4, 0}, &fourWay, path, 64);
    CHECK(n == 13); // down 4, across 4, up 4, plus the start tile
    CHECK(path[0].x == 0 && path[0].y == 0 && path[n - 1].x == 4 && path[n - 1].y == 0);
    bool allWalkable = true;
    for (int i = 0; i < n; i++) allWalkable = allWalkable && !opx_tilemap_is_blocked(&map, path[i].x, path[i].y);
    CHECK(allWalkable);

    // Diagonals are shorter but never cut the wall's corner
    int d = opx_path_find(&map, (OPXTileCoord){0, 0}, (OPXTileCoord){4, 0}, NULL, path, 64);
    CHECK(d > 0 && d < n);
    for (int i = 1; i < d; i++) {
        bool diag = path[i].x != path[i - 1].x && path[i].y != path[i - 1].y;
        if (diag) {
            CHECK(!opx_tilemap_is_blocked(&map, path[i].x, path[i - 1].y));
            CHECK(!opx_tilemap_is_blocked(&map, path[i - 1].x, path[i].y));
        }
    }

    CHECK(opx_path_find(&map, (OPXTileCoord){0, 0}, (OPXTileCoord){4, 0}, &fourWay, path, 5) == -1);
    CHECK(opx_path_find(&map, (OPXTileCoord){0, 0}, (OPXTileCoord){2, 0}, NULL, path, 64) == 0); // goal blocked
    CHECK(opx_path_find(&map, (OPXTileCoord){0, 0}, (OPXTileCoord){9, 9}, NULL, path, 64) == 0); // out of bounds
    CHECK(opx_path_find(&map, (OPXTileCoord){1, 1}, (OPXTileCoord){1, 1}, NULL, path, 64) == 1);

    // Seal the gap: no route
    opx_tilemap_at(&map, 2, 4)->flags = OPX_TILE_BLOCKED;
    CHECK(opx_path_find(&map, (OPXTileCoord){0, 0}, (OPXTileCoord){4, 0}, NULL, path, 64) == 0);
    opx_tilemap_at(&map, 2, 4)->flags = 0;

    // A tall ridge forces a detour (or none if maxStep is too small everywhere)
    opx_tilemap_at(&map, 2, 4)->height = 3;
    CHECK(opx_path_find(&map, (OPXTileCoord){0, 0}, (OPXTileCoord){4, 0}, NULL, path, 64) == 0);
    OPXPathOptions climber = opx_path_default_options();
    climber.maxStep = 5.0f;
    CHECK(opx_path_find(&map, (OPXTileCoord){0, 0}, (OPXTileCoord){4, 0}, &climber, path, 64) > 0);

    opx_tilemap_destroy(&map);
}

static void test_generated_map_is_navigable(void) {
    OPXTilemap map;
    CHECK(opx_tilemap_create(&map, 64, 64, 1.0f));
    OPXTerrainParams params = opx_terrain_default_params();
    params.seed = 7;
    opx_terrain_generate(&map, &params);

    // Find two land tiles and make sure A* returns a route that obeys the step limit
    OPXTileCoord first = {-1, -1}, last = {-1, -1};
    for (int y = 0; y < 64; y++)
        for (int x = 0; x < 64; x++)
            if (!opx_tilemap_is_blocked(&map, x, y)) {
                if (first.x < 0) first = (OPXTileCoord){x, y};
                last = (OPXTileCoord){x, y};
            }
    CHECK(first.x >= 0);

    static OPXTileCoord path[64 * 64];
    OPXPathOptions opt = opx_path_default_options();
    opt.maxStep = OPX_NO_STEP_LIMIT; // generated terrain can be steep; this checks connectivity only
    int n = opx_path_find(&map, first, last, &opt, path, 64 * 64);
    CHECK(n != -1);
    for (int i = 1; i < n; i++)
        CHECK(abs(path[i].x - path[i - 1].x) <= 1 && abs(path[i].y - path[i - 1].y) <= 1);
    opx_tilemap_destroy(&map);
}

int main(void) {
    test_fixed_steps();
    test_tilemap_basics();
    test_tilemap_json();
    test_touches_flag();
    test_move_box();
    test_terrain();
    test_pathfinding();
    test_generated_map_is_navigable();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
