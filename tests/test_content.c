// Content tests: every project shipped in the repo (the starter template, the demo and the tutorial
// game) must open, and the tutorial game's scenes, maps and files must be consistent.
// Run from the engine folder (make test does).
#define _POSIX_C_SOURCE 200809L
#include "opxium/opxium.h"
#include "cJSON.h"
#include <dirent.h>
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

static bool file_exists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

static bool has_action(const OPXInput* in, const char* name) {
    for (int i = 0; i < in->actionCount; i++)
        if (strcmp(in->actions[i].name, name) == 0) return true;
    return false;
}

static void test_project_opens(const char* root) {
    OPXProject project;
    if (opx_project_open(&project, root) != OPXIUM_SUCCESS) {
        fprintf(stderr, "FAIL: %s does not follow the project layout\n", root);
        failures++;
        return;
    }
    OPXInput input;
    opx_input_init(&input, NULL);
    if (!opx_input_load_map(&input, &project, "controls.json")) {
        fprintf(stderr, "FAIL: %s/input/controls.json is not a valid action map\n", root);
        failures++;
    }
    CHECK(has_action(&input, "quit"));        // every project can be closed

    OpxiumConfig config = opxium_default_config();
    opx_project_load_config(&project, &config);
    CHECK(config.windowWidth > 0 && config.windowHeight > 0);
}

// Flood fill from `from` with maxStep 1: can a character that can step up and down one level reach `to`?
static bool reachable(const OPXTilemap* map, OPXTileCoord from, OPXTileCoord to) {
    size_t n = (size_t)map->width * (size_t)map->height;
    char* seen = calloc(n, 1);
    OPXTileCoord* queue = malloc(n * sizeof(*queue));
    size_t head = 0, tail = 0;
    queue[tail++] = from;
    seen[from.y * map->width + from.x] = 1;
    bool found = false;
    while (head < tail && !found) {
        OPXTileCoord c = queue[head++];
        if (c.x == to.x && c.y == to.y) found = true;
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; k++) {
            OPXTileCoord next = {c.x + dx[k], c.y + dy[k]};
            if (!opx_tilemap_can_step(map, c, next, 1.0f) || seen[next.y * map->width + next.x]) continue;
            seen[next.y * map->width + next.x] = 1;
            queue[tail++] = next;
        }
    }
    free(seen);
    free(queue);
    return found;
}

static void check_scene(const OPXProject* project, const OPXInput* input, const char* file) {
    char name[64];
    snprintf(name, sizeof(name), "%.*s", (int)(strlen(file) - 5), file);   // strip ".json"

    char* text = opx_project_read_file(project, OPX_DIR_SCENES, file, NULL);
    CHECK(text != NULL);
    if (!text) return;
    OPXScene scene;
    bool parsed = opx_scene_parse(&scene, name, text);
    free(text);
    CHECK(parsed);
    if (!parsed) return;

    // Everything the scene refers to exists
    OPXTilemap map;
    bool loaded = opx_tilemap_load(&map, project, scene.tilemapFile);
    CHECK(loaded);
    char path[OPX_PATH_MAX];
    if (scene.tilesetFile[0]) {
        CHECK(opx_project_resolve(project, OPX_DIR_ASSETS, scene.tilesetFile, path, sizeof(path)) && file_exists(path));
    }
    if (scene.musicFile[0]) {
        CHECK(opx_project_resolve(project, OPX_DIR_AUDIO, scene.musicFile, path, sizeof(path)) && file_exists(path));
    }

    int players = 0, flags = 0, coins = 0;
    for (int i = 0; loaded && i < scene.entityCount; i++) {
        const OPXSceneEntity* e = &scene.entities[i];
        CHECK(opx_tilemap_in_bounds(&map, e->tileX, e->tileY));            // placed on the map
        CHECK(!opx_tilemap_is_blocked(&map, e->tileX, e->tileY));          // not inside a wall or water
        if (strcmp(e->type, "player") == 0) players++;
        if (strcmp(e->type, "flag") == 0) flags++;
        if (strcmp(e->type, "coin") == 0) coins++;
    }
    CHECK(players == 1 && flags == 1 && coins >= 5);

    // Every tile id the map uses is a frame of the tileset (or deliberately empty)
    if (loaded && scene.tilesetFile[0]) {
        for (int i = 0; i < map.width * map.height; i++)
            CHECK(map.tiles[i].id == OPX_TILE_NONE || map.tiles[i].id < 180);   // tiles.png has 20 x 9 frames
    }

    // The island is meant to be finished on foot: the flag must be reachable
    if (loaded && scene.mode == OPX_SCENE_TOPDOWN_25D) {
        OPXTileCoord start = {0, 0}, goal = {0, 0};
        for (int i = 0; i < scene.entityCount; i++) {
            if (strcmp(scene.entities[i].type, "player") == 0) start = (OPXTileCoord){scene.entities[i].tileX, scene.entities[i].tileY};
            if (strcmp(scene.entities[i].type, "flag") == 0) goal = (OPXTileCoord){scene.entities[i].tileX, scene.entities[i].tileY};
        }
        CHECK(reachable(&map, start, goal));
        for (int i = 0; i < scene.entityCount; i++) {
            if (strcmp(scene.entities[i].type, "coin") != 0) continue;
            CHECK(reachable(&map, start, (OPXTileCoord){scene.entities[i].tileX, scene.entities[i].tileY}));
        }
    }

    // The tower: the hero starts standing on something solid
    if (loaded && scene.mode == OPX_SCENE_SIDEVIEW_2D) {
        for (int i = 0; i < scene.entityCount; i++) {
            if (strcmp(scene.entities[i].type, "player") != 0) continue;
            bool ground = false;
            for (int y = scene.entities[i].tileY; y < map.height && y < scene.entities[i].tileY + 3; y++)
                if (opx_tilemap_is_blocked(&map, scene.entities[i].tileX, y)) ground = true;
            CHECK(ground);
        }
    }
    (void)input;
    if (loaded) opx_tilemap_destroy(&map);
    opx_scene_free(&scene, NULL);
}

static void test_coin_quest(void) {
    const char* root = "examples/coin-quest";
    OPXProject project;
    if (opx_project_open(&project, root) != OPXIUM_SUCCESS) { failures++; return; }

    // The actions the game's code asks for
    OPXInput input;
    opx_input_init(&input, NULL);
    CHECK(opx_input_load_map(&input, &project, "controls.json"));
    const char* actions[] = {"left", "right", "up", "down", "jump", "quit"};
    for (size_t i = 0; i < sizeof(actions) / sizeof(actions[0]); i++) CHECK(has_action(&input, actions[i]));

    // Files the game loads by name
    const char* assets[] = {"tilesets/tiles.png", "sprites/characters.png"};
    const char* sounds[] = {"sfx/coin.ogg", "sfx/jump.ogg", "sfx/land.ogg", "sfx/win.ogg"};
    char path[OPX_PATH_MAX];
    for (size_t i = 0; i < sizeof(assets) / sizeof(assets[0]); i++)
        CHECK(opx_project_resolve(&project, OPX_DIR_ASSETS, assets[i], path, sizeof(path)) && file_exists(path));
    for (size_t i = 0; i < sizeof(sounds) / sizeof(sounds[0]); i++)
        CHECK(opx_project_resolve(&project, OPX_DIR_AUDIO, sounds[i], path, sizeof(path)) && file_exists(path));
    CHECK(file_exists("examples/coin-quest/assets/KENNEY-PIXEL-PLATFORMER-LICENSE.txt"));   // credit travels with the art
    CHECK(file_exists("examples/coin-quest/audio/KENNEY-DIGITAL-AUDIO-LICENSE.txt"));

    // Every scene, and the two the game switches between must exist
    char scenesDir[OPX_PATH_MAX];
    CHECK(opx_project_resolve(&project, OPX_DIR_SCENES, "", scenesDir, sizeof(scenesDir)));
    DIR* dir = opendir(scenesDir);
    CHECK(dir != NULL);
    int sceneCount = 0;
    bool hasIsland = false, hasTower = false;
    for (struct dirent* e = dir ? readdir(dir) : NULL; e; e = readdir(dir)) {
        size_t len = strlen(e->d_name);
        if (len < 6 || strcmp(e->d_name + len - 5, ".json") != 0) continue;
        sceneCount++;
        if (strcmp(e->d_name, "island.json") == 0) hasIsland = true;
        if (strcmp(e->d_name, "tower.json") == 0) hasTower = true;
        check_scene(&project, &input, e->d_name);
    }
    if (dir) closedir(dir);
    CHECK(sceneCount >= 2 && hasIsland && hasTower);
}

int main(void) {
    test_project_opens("templates/project");
    test_project_opens("examples/demo");
    test_project_opens("examples/coin-quest");
    test_coin_quest();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
