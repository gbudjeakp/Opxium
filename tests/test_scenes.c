// Unit tests for scene files, the spawn registry and the asset name table (no GPU needed)
#include "opxium/ecs.h"
#include "opxium/scene.h"
#include "opxium/assets.h"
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

static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

static const char* VALID =
    "{\"mode\":\"sideview2d\",\"tilemap\":\"tilemaps/level.json\","
    "\"tileset\":{\"texture\":\"tilesets/town.png\",\"tileW\":16,\"tileH\":16,\"spacing\":1},"
    "\"camera\":{\"zoom\":3,\"heightScale\":6},\"music\":\"music/theme.ogg\","
    "\"entities\":["
    "{\"type\":\"coin\",\"tile\":[5,7],\"props\":{\"value\":10,\"label\":\"gold\"}},"
    "{\"type\":\"player\",\"tile\":[2,3],\"z\":4},"
    "{\"type\":\"ghost\",\"tile\":[0,0]}]}";

static void test_parse(void) {
    OPXScene scene;
    CHECK(opx_scene_parse(&scene, "level", VALID));
    CHECK(scene.mode == OPX_SCENE_SIDEVIEW_2D);
    CHECK(strcmp(scene.tilemapFile, "tilemaps/level.json") == 0);
    CHECK(strcmp(scene.tilesetFile, "tilesets/town.png") == 0);
    CHECK(scene.tileW == 16 && scene.tileH == 16 && scene.tileSpacing == 1);
    CHECK(near(scene.zoom, 3) && near(scene.heightScale, 6));
    CHECK(strcmp(scene.musicFile, "music/theme.ogg") == 0);
    CHECK(scene.entityCount == 3);

    const OPXSceneEntity* coin = &scene.entities[0];
    CHECK(strcmp(coin->type, "coin") == 0 && coin->tileX == 5 && coin->tileY == 7 && !coin->hasZ);
    CHECK(near((float)opx_entity_prop_number(coin, "value", -1), 10));
    CHECK(near((float)opx_entity_prop_number(coin, "missing", 7), 7));
    CHECK(strcmp(opx_entity_prop_string(coin, "label", "?"), "gold") == 0);
    CHECK(strcmp(opx_entity_prop_string(coin, "value", "?"), "?") == 0);   // wrong type -> fallback
    CHECK(scene.entities[1].hasZ && near(scene.entities[1].position.z, 4));
    CHECK(opx_entity_prop_number(&scene.entities[1], "value", 3) == 3);    // no props at all
    opx_scene_free(&scene, NULL);

    // Defaults: mode is top-down, tileset and entities are optional
    CHECK(opx_scene_parse(&scene, "bare", "{\"tilemap\":\"m.json\"}"));
    CHECK(scene.mode == OPX_SCENE_TOPDOWN_25D && scene.entityCount == 0 && scene.tilesetFile[0] == 0);
    CHECK(near(scene.zoom, 1));
    opx_scene_free(&scene, NULL);
}

static void test_background(void) {
    OPXScene scene;
    CHECK(opx_scene_parse(&scene, "sky", "{\"tilemap\":\"m.json\",\"background\":[135,206,235]}"));
    CHECK(scene.hasBackground && scene.background[0] == 135 && scene.background[1] == 206 && scene.background[2] == 235);
    opx_scene_free(&scene, NULL);
    CHECK(opx_scene_parse(&scene, "none", "{\"tilemap\":\"m.json\"}") && !scene.hasBackground);
    opx_scene_free(&scene, NULL);

    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"background\":[1,2]}"));
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"background\":[1,2,300]}"));
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"background\":\"blue\"}"));
}

static void test_parse_errors(void) {
    OPXScene scene;
    CHECK(!opx_scene_parse(&scene, "x", "not json"));
    CHECK(!opx_scene_parse(&scene, "x", "{}"));                                           // no tilemap
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"mode\":\"3d\"}"));    // unknown mode
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"tileset\":{}}"));     // no texture
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"tileset\":{\"texture\":\"a.png\",\"tileW\":0}}"));
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"camera\":{\"zoom\":0}}"));
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"entities\":{}}"));
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"entities\":[{\"type\":\"a\"}]}"));       // no tile
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"entities\":[{\"tile\":[1,1]}]}"));      // no type
    CHECK(!opx_scene_parse(&scene, "x", "{\"tilemap\":\"m.json\",\"entities\":[{\"type\":\"a\",\"tile\":[1]}]}"));
}

typedef struct { int coins, players; OPXComponentID tag; } SpawnCounts;

static void spawn_coin(const OPXSpawnContext* ctx) {
    SpawnCounts* counts = ctx->userData;
    OPXEntity e = opx_entity_create(ctx->world);
    opx_component_add(ctx->world, e, counts->tag);
    counts->coins++;
}

static void spawn_player(const OPXSpawnContext* ctx) {
    SpawnCounts* counts = ctx->userData;
    // A spawner may create several entities; all are cleaned up with the scene
    opx_entity_create(ctx->world);
    opx_entity_create(ctx->world);
    counts->players++;
}

static void test_spawn(void) {
    OPXWorld world;
    opx_world_init(&world);
    SpawnCounts counts = {0};
    counts.tag = opx_component_register(&world, sizeof(int));

    OPXEntity persistent = opx_entity_create(&world);   // not part of the scene

    OPXSpawnRegistry registry = {0};
    CHECK(opx_spawn_register(&registry, "coin", spawn_coin, &counts));
    CHECK(opx_spawn_register(&registry, "player", spawn_player, &counts));
    CHECK(!opx_spawn_register(&registry, "", spawn_coin, NULL));
    CHECK(!opx_spawn_register(&registry, "coin", NULL, NULL));
    CHECK(registry.count == 2);
    CHECK(opx_spawn_register(&registry, "coin", spawn_coin, &counts) && registry.count == 2); // replaced

    OPXScene scene;
    CHECK(opx_scene_parse(&scene, "level", VALID));
    int created = opx_scene_spawn(&scene, &registry, NULL, &world);
    CHECK(created == 2);                       // "ghost" has no spawner and is skipped
    CHECK(counts.coins == 1 && counts.players == 1);
    CHECK(scene.lastSpawned - scene.firstSpawned + 1 == 3);   // one coin and two player entities
    CHECK(world.entityCount == 4);

    // A coin is collected and the game creates something else, which gets the coin's old id
    opx_entity_destroy(&world, persistent + 1);
    OPXEntity later = opx_entity_create(&world);
    CHECK(later == persistent + 1 && world.entityCount == 4);

    opx_scene_free(&scene, &world);
    CHECK(world.entityCount == 2 && opx_entity_alive(&world, persistent) && opx_entity_alive(&world, later));

    CHECK(opx_scene_spawn(&scene, NULL, NULL, &world) == 0);   // scene was freed: nothing to spawn
    opx_world_destroy(&world);
}

static void test_registry_limits(void) {
    OPXSpawnRegistry registry = {0};
    char name[16];
    for (int i = 0; i < OPX_SCENE_MAX_TYPES; i++) {
        snprintf(name, sizeof(name), "t%d", i);
        CHECK(opx_spawn_register(&registry, name, spawn_coin, NULL));
    }
    CHECK(!opx_spawn_register(&registry, "one-too-many", spawn_coin, NULL));
    char longName[OPX_SCENE_TYPE_MAX + 1];
    memset(longName, 'a', sizeof(longName));
    longName[sizeof(longName) - 1] = '\0';
    CHECK(!opx_spawn_register(&registry, longName, spawn_coin, NULL));
}

static void test_asset_map(void) {
    OPXAssetMap* map = calloc(1, sizeof(*map));
    uint32_t v = 99;
    CHECK(!opx_assetmap_find(map, "sprites/hero.png", &v) && v == 99);
    CHECK(opx_assetmap_add(map, "sprites/hero.png", 3));
    CHECK(opx_assetmap_find(map, "sprites/hero.png", &v) && v == 3);
    CHECK(opx_assetmap_add(map, "sprites/hero.png", 8) && map->count == 1);   // replaces
    CHECK(opx_assetmap_find(map, "sprites/hero.png", &v) && v == 8);
    CHECK(!opx_assetmap_find(map, "sprites/hero", &v));                       // exact match only

    char longKey[OPX_ASSET_KEY_MAX + 10];
    memset(longKey, 'k', sizeof(longKey));
    longKey[sizeof(longKey) - 1] = '\0';
    CHECK(!opx_assetmap_add(map, longKey, 1));

    char key[32];
    for (int i = 1; i < 5000; i++) {   // no limit: it grows
        snprintf(key, sizeof(key), "file%d", i);
        CHECK(opx_assetmap_add(map, key, (uint32_t)i));
    }
    CHECK(map->count == 5000);
    CHECK(opx_assetmap_find(map, "file4321", &v) && v == 4321);
    CHECK(opx_assetmap_find(map, "sprites/hero.png", &v) && v == 8);
    opx_assetmap_free(map);
    CHECK(map->count == 0 && !opx_assetmap_find(map, "file1", &v));
    free(map);
}

int main(void) {
    test_parse();
    test_background();
    test_parse_errors();
    test_spawn();
    test_registry_limits();
    test_asset_map();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
