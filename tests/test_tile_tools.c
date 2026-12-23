// Unit tests for building maps in code: filling, lines, flood fill, stamps, finding and autotiling
#include "opxium/tilemap.h"
#include <math.h>
#include <stdio.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static uint16_t id_at(const OPXTilemap* m, int x, int y) { return opx_tilemap_at(m, x, y)->id; }

static void test_drawing(void) {
    OPXTilemap map;
    CHECK(opx_tilemap_create(&map, 10, 8, 16));
    opx_tilemap_fill(&map, opx_tile(OPX_TILE_NONE, 0));
    CHECK(opx_tilemap_count(&map, OPX_TILE_NONE) == 80);

    opx_tilemap_fill_rect(&map, -2, 6, 20, 5, opx_tile(1, OPX_TILE_BLOCKED));   // clipped at the edges
    CHECK(opx_tilemap_count(&map, 1) == 20);
    CHECK(opx_tilemap_is_blocked(&map, 0, 7) && !opx_tilemap_is_blocked(&map, 0, 5));

    opx_tilemap_outline_rect(&map, 1, 1, 4, 3, opx_tile(2, 0));
    CHECK(opx_tilemap_count(&map, 2) == 10);                       // a 4x3 ring
    CHECK(id_at(&map, 2, 2) == OPX_TILE_NONE);                       // hollow

    opx_tilemap_line(&map, 0, 0, 9, 0, opx_tile(3, 0));
    CHECK(opx_tilemap_count(&map, 3) == 10);
    opx_tilemap_line(&map, 9, 5, 6, 2, opx_tile(4, 0));            // diagonal: one tile per row
    CHECK(opx_tilemap_count(&map, 4) == 4 && id_at(&map, 7, 3) == 4);

    CHECK(!opx_tilemap_set(&map, 99, 0, opx_tile(5, 0)));
    CHECK(opx_tilemap_set(&map, 2, 2, opx_tile(5, 0)) && id_at(&map, 2, 2) == 5);

    opx_tilemap_fill(&map, opx_tile(0, 0));
    opx_tilemap_fill_circle(&map, 5, 4, 2, opx_tile(6, 0));
    CHECK(id_at(&map, 5, 4) == 6 && id_at(&map, 7, 4) == 6 && id_at(&map, 7, 6) == 0);   // round, not square
    opx_tilemap_destroy(&map);
}

static void test_flood_and_flags(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 6, 6, 16);
    opx_tilemap_outline_rect(&map, 0, 0, 6, 6, opx_tile(1, OPX_TILE_BLOCKED));   // a walled room of 0s
    opx_tilemap_set(&map, 3, 3, opx_tile(1, OPX_TILE_BLOCKED));                  // a pillar inside
    CHECK(opx_tilemap_flood_fill(&map, 2, 2, opx_tile(7, 0)) == 15);           // 16 inside, less the pillar
    CHECK(id_at(&map, 3, 3) == 1 && id_at(&map, 0, 0) == 1);                     // walls untouched
    CHECK(opx_tilemap_flood_fill(&map, 2, 2, opx_tile(7, OPX_TILE_HAZARD)) == 15); // same id: still ends
    CHECK(opx_tilemap_flood_fill(&map, -1, 0, opx_tile(9, 0)) == 0);

    opx_tilemap_set_flags_for(&map, 7, OPX_TILE_ONEWAY);
    CHECK(opx_tilemap_at(&map, 2, 2)->flags == OPX_TILE_ONEWAY);
    CHECK(opx_tilemap_at(&map, 0, 0)->flags == OPX_TILE_BLOCKED);

    OPXTileCoord where[4];
    CHECK(opx_tilemap_find(&map, 1, where) && where[0].x == 0 && where[0].y == 0);
    CHECK(opx_tilemap_find_all(&map, 7, where, 4) == 15 && where[3].x == 4 && where[3].y == 1);
    CHECK(!opx_tilemap_find(&map, 42, where));
    opx_tilemap_destroy(&map);
}

static void test_stamps_and_world(void) {
    OPXTilemap map, tree, part;
    opx_tilemap_create(&map, 8, 8, 16);
    opx_tilemap_create(&tree, 3, 2, 16);
    opx_tilemap_fill(&tree, opx_tile(OPX_TILE_NONE, 0));
    opx_tilemap_set(&tree, 1, 0, opx_tile(8, 0));
    opx_tilemap_set(&tree, 1, 1, opx_tile(9, OPX_TILE_BLOCKED));
    opx_tilemap_fill(&map, opx_tile(2, 0));
    opx_tilemap_paste(&map, 6, 6, &tree);                 // partly off the edge
    CHECK(id_at(&map, 7, 6) == 8 && id_at(&map, 7, 7) == 9);
    CHECK(id_at(&map, 6, 6) == 2);                          // a hole in the stamp keeps the grass

    CHECK(opx_tilemap_copy_rect(&part, &map, 6, 6, 2, 2));
    CHECK(part.width == 2 && id_at(&part, 1, 1) == 9);
    CHECK(!opx_tilemap_copy_rect(&part, &map, 7, 7, 2, 2) || (opx_tilemap_destroy(&part), false));

    OPXRect r = opx_tilemap_tile_rect(&map, (OPXTileCoord){2, 3});
    CHECK(r.x == 32 && r.y == 48 && r.w == 16);
    OPXRect b = opx_tilemap_bounds(&map);
    CHECK(b.w == 128 && b.h == 128);
    CHECK(opx_tilemap_at_world(&map, vec2(120, 120))->id == 9);
    CHECK(opx_tilemap_at_world(&map, vec2(-1, 5)) == NULL);
    Vec2 s = opx_tilemap_snap(&map, vec2(20, 33));
    CHECK(s.x == 24 && s.y == 40);
    opx_tilemap_destroy(&map);
    opx_tilemap_destroy(&tree);
}

static void test_autotile(void) {
    // . . . . .
    // . W W W .
    // . W W W .
    // . . . . W
    OPXTilemap map;
    opx_tilemap_create(&map, 5, 4, 16);
    opx_tilemap_fill(&map, opx_tile(0, 0));
    opx_tilemap_fill_rect(&map, 1, 1, 3, 2, opx_tile(100, OPX_TILE_BLOCKED));
    opx_tilemap_set(&map, 4, 3, opx_tile(100, OPX_TILE_BLOCKED));

    OPXAutotile rule = {.terrain = 100};
    for (int i = 0; i < 16; i++) rule.tiles[i] = (uint16_t)(200 + i);
    CHECK(opx_autotile_mask(&map, &rule, 1, 1) == (OPX_AUTO_RIGHT | OPX_AUTO_DOWN));
    CHECK(opx_tilemap_autotile(&map, &rule) == 7);
    CHECK(id_at(&map, 1, 1) == 200 + (OPX_AUTO_RIGHT | OPX_AUTO_DOWN));            // top-left corner
    CHECK(id_at(&map, 2, 1) == 200 + (OPX_AUTO_RIGHT | OPX_AUTO_DOWN | OPX_AUTO_LEFT));
    CHECK(id_at(&map, 4, 3) == 200);                                                 // alone
    CHECK(opx_tilemap_at(&map, 1, 1)->flags == OPX_TILE_BLOCKED);                    // flags stay
    CHECK(opx_tilemap_autotile(&map, &rule) == 0);                                   // again: nothing to do

    opx_tilemap_set(&map, 4, 2, opx_tile(100, 0));                                   // grow it and run again
    opx_tilemap_autotile(&map, &rule);
    CHECK(id_at(&map, 4, 3) == 200 + OPX_AUTO_UP);
    CHECK(id_at(&map, 3, 2) == 200 + (OPX_AUTO_UP | OPX_AUTO_LEFT | OPX_AUTO_RIGHT));

    rule.edgesMatch = true;                                                          // the border is wall too
    CHECK(opx_autotile_mask(&map, &rule, 4, 3) == (OPX_AUTO_UP | OPX_AUTO_RIGHT | OPX_AUTO_DOWN));

    // A 3x3 block in a tileset 10 wide, starting at tile 21
    OPXAutotile block = opx_autotile_3x3(1, 21, 10);
    CHECK(block.tiles[OPX_AUTO_RIGHT | OPX_AUTO_DOWN] == 21);                        // top left
    CHECK(block.tiles[OPX_AUTO_LEFT | OPX_AUTO_RIGHT | OPX_AUTO_DOWN] == 22);         // top
    CHECK(block.tiles[15] == 32);                                                    // middle
    CHECK(block.tiles[OPX_AUTO_UP | OPX_AUTO_LEFT] == 43);                           // bottom right
    CHECK(block.tiles[OPX_AUTO_LEFT | OPX_AUTO_RIGHT] == 22);                        // a thin strip: the top
    opx_tilemap_destroy(&map);
}

int main(void) {
    test_drawing();
    test_flood_and_flags();
    test_stamps_and_world();
    test_autotile();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
