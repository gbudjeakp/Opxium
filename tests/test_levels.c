// Unit tests for levels drawn as text (no GPU needed)
#include "opxium/opxium.h"
#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static const OPXLevel SIDE = {
    .mode   = OPX_SCENE_SIDEVIEW_2D,
    .zoom   = 3,
    .rows   = {"..o",
               "P==.",
               "####",
               "####"},
    .legend = {{'#', .tile = 4, .top = 22, .flags = OPX_TILE_BLOCKED},
               {'=', .tile = 49, .flags = OPX_TILE_ONEWAY},
               {'o', .spawn = "coin", .value = 10},
               {'P', .spawn = "player"}},
};

static void test_picture(void) {
    OPXScene s;
    CHECK(opx_level_build(&s, "side", &SIDE, NULL, 18.0f, 180, NULL));
    CHECK(s.map.width == 4 && s.map.height == 4 && s.map.tileSize == 18.0f);   // the short row is filled up
    CHECK(s.mode == OPX_SCENE_SIDEVIEW_2D && s.zoom == 3.0f && strcmp(s.name, "side") == 0);

    CHECK(opx_tilemap_at(&s.map, 0, 0)->id == OPX_TILE_NONE);
    CHECK(opx_tilemap_at(&s.map, 3, 0)->id == OPX_TILE_NONE);
    CHECK(opx_tilemap_at(&s.map, 1, 1)->id == 49 && opx_tilemap_at(&s.map, 1, 1)->flags == OPX_TILE_ONEWAY);
    CHECK(opx_tilemap_at(&s.map, 0, 2)->id == 22 && opx_tilemap_at(&s.map, 1, 2)->id == 22);   // open above
    CHECK(opx_tilemap_at(&s.map, 0, 3)->id == 4 && opx_tilemap_at(&s.map, 0, 3)->flags == OPX_TILE_BLOCKED);

    CHECK(s.entityCount == 2);
    CHECK(strcmp(s.entities[0].type, "coin") == 0 && s.entities[0].tileX == 2 && s.entities[0].tileY == 0);
    CHECK(s.entities[0].value == 10.0f && opx_entity_prop_number(&s.entities[0], "value", 1) == 10.0);
    CHECK(opx_entity_prop_number(&s.entities[1], "value", 1) == 1.0);          // not given
    opx_scene_free(&s, NULL);
}

static void test_topdown(void) {
    static const OPXLevel level = {
        .rows   = {"gGc"},
        .legend = {{'g', .tile = 0, .flags = 0},      // tile 0 is a tile like any other
                   {'G', .tile = 1, .height = 2},
                   {'c', .spawn = "coin", .on = 'G'}},
    };
    OPXScene s;
    CHECK(opx_level_build(&s, "top", &level, NULL, 16.0f, 2, NULL));
    CHECK(s.mode == OPX_SCENE_TOPDOWN_25D && s.heightScale == 8.0f);
    CHECK(opx_tilemap_at(&s.map, 0, 0)->id == 0);
    CHECK(opx_tilemap_at(&s.map, 2, 0)->id == 1 && opx_tilemap_at(&s.map, 2, 0)->height == 2);   // what it stands on
    CHECK(s.entityCount == 1);
    opx_scene_free(&s, NULL);
}

static void test_file_text(void) {
    OPXScene s;
    CHECK(opx_level_build(&s, "file", &SIDE, "P..\r\n\r\n####\n\n\n", 16.0f, 0, NULL));
    CHECK(s.map.width == 4 && s.map.height == 3);    // Windows line ends; blank lines at the end dropped
    CHECK(opx_tilemap_at(&s.map, 0, 1)->id == OPX_TILE_NONE && opx_tilemap_at(&s.map, 3, 2)->id == 22);
    opx_scene_free(&s, NULL);
}

static void generate(OPXScene* scene, void* userData) {
    opx_tilemap_at(&scene->map, 4, 5)->id = (uint16_t)*(int*)userData;
    for (int i = 0; i < 100; i++) opx_scene_add(scene, "coin", i % 10, i / 10);
}

static void test_build(void) {
    static const OPXLevel level = {.width = 10, .height = 12, .build = generate};
    int id = 7;
    OPXScene s;
    CHECK(opx_level_build(&s, "made", &level, NULL, 16.0f, 0, &id));
    CHECK(s.map.width == 10 && s.map.height == 12 && opx_tilemap_at(&s.map, 4, 5)->id == 7);
    CHECK(s.entityCount == 100 && s.entities[99].tileX == 9 && s.entities[99].tileY == 9);
    CHECK(opx_scene_add(&s, "", 0, 0) == NULL);
    opx_scene_free(&s, NULL);
}

static void test_mistakes(void) {
    printf("(six messages about mistakes in levels are expected)\n");
    OPXScene s;
    static const OPXLevel empty = {.zoom = 1};
    CHECK(!opx_level_build(&s, "empty", &empty, NULL, 16.0f, 0, NULL));
    opx_scene_free(&s, NULL);

    CHECK(!opx_level_build(&s, "few tiles", &SIDE, NULL, 16.0f, 10, NULL));   // tiles 22 and 49 do not exist
    opx_scene_free(&s, NULL);

    static const OPXLevel lost = {.rows = {"c"}, .legend = {{'c', .spawn = "coin", .on = 'g'}}};
    CHECK(!opx_level_build(&s, "lost", &lost, NULL, 16.0f, 0, NULL));
    opx_scene_free(&s, NULL);

    // A character nobody explained is pointed out and left empty; the level still works
    static const OPXLevel typo = {.rows = {"#?#"}, .legend = {{'#', .tile = 1}}};
    CHECK(opx_level_build(&s, "typo", &typo, NULL, 16.0f, 0, NULL));
    CHECK(opx_tilemap_at(&s.map, 1, 0)->id == OPX_TILE_NONE && opx_tilemap_at(&s.map, 2, 0)->id == 1);
    opx_scene_free(&s, NULL);
}

int main(void) {
    test_picture();
    test_topdown();
    test_file_text();
    test_build();
    test_mistakes();
    if (failures) { printf("%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
