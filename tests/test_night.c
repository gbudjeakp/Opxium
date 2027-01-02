// Unit tests for lights, isometric cameras and scenes, popups and the debug view (no GPU or window needed)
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

// Is a point inside an outline?
static bool inside(const Vec2* p, int count, Vec2 at) {
    bool in = false;
    for (int i = 0, j = count - 1; i < count; j = i++)
        if ((p[i].y > at.y) != (p[j].y > at.y) && at.x < (p[j].x - p[i].x) * (at.y - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in;
    return in;
}

static void test_light_shape(void) {
    static Vec2 shape[512];
    int n = opx_light_shape(NULL, 0, vec2(50, 50), 40, shape, 512);
    CHECK(n > 8);
    for (int i = 0; i < n; i++) CHECK(fabsf(vec2_dist(shape[i], vec2(50, 50)) - 40) < 2);

    OPXTilemap map;
    CHECK(opx_tilemap_create(&map, 20, 20, 16));
    const Vec2 lamp = vec2(10.5f * 16, 10.5f * 16);
    for (int x = 8; x <= 12; x++) opx_tilemap_set(&map, x, 7, opx_tile(1, OPX_TILE_BLOCKED));
    n = opx_light_shape(&map, OPX_TILE_BLOCKED, lamp, 100, shape, 512);
    CHECK(n > 8 && n <= 512);
    CHECK(inside(shape, n, vec2(lamp.x, 9 * 16)));                // before the wall
    CHECK(!inside(shape, n, vec2(lamp.x, 5 * 16)));               // behind it
    CHECK(inside(shape, n, vec2(lamp.x, 15 * 16)));               // the other way
    CHECK(inside(shape, n, vec2(lamp.x + 80, lamp.y)) && !inside(shape, n, vec2(lamp.x + 105, lamp.y)));
    n = opx_light_shape(&map, OPX_TILE_HAZARD, lamp, 100, shape, 512);
    CHECK(inside(shape, n, vec2(lamp.x, 5 * 16)));                // those do not stop it

    // Never more points than there is room for, wherever it stands and whatever is round it
    opx_rand_seed(2);
    for (int i = 0; i < 400; i++) opx_tilemap_set(&map, i % 20, i / 20, opx_tile(1, (i * 7) % 5 < 2 ? OPX_TILE_BLOCKED : 0));
    for (int i = 0; i < 300; i++) {
        n = opx_light_shape(&map, OPX_TILE_BLOCKED, vec2(opx_rand_float(-40, 360), opx_rand_float(-40, 360)), opx_rand_float(1, 200), shape, 512);
        CHECK(n >= 0 && n <= 512);
        for (int k = 0; k < n; k++) CHECK(isfinite(shape[k].x) && isfinite(shape[k].y));
        CHECK(opx_light_shape(&map, OPX_TILE_BLOCKED, lamp, 90, shape, 10) <= 10);
    }
    opx_tilemap_destroy(&map);
}

static void test_iso_camera(void) {
    OPXTilemap map;
    CHECK(opx_tilemap_create(&map, 10, 10, 32));
    opx_tilemap_at(&map, 5, 5)->height = 3;
    OPXCamera cam = {.projection = OPX_PROJ_ISO, .zoom = 2, .tileSize = 32, .isoTileW = 64, .isoTileH = 32, .heightScale = 8,
                     .viewW = 800, .viewH = 600, .position = {{160, 160}}, .ground = &map};
    const Vec2 ways[] = {vec2(1, 0), vec2(-1, 0), vec2(0, 1), vec2(0, -1)};
    for (int i = 0; i < 4; i++) {                                 // what is pressed is where it goes on the screen
        const Vec2 w = opx_camera_turn(&cam, ways[i]);
        const Vec2 a = opx_camera_world_to_screen(&cam, vec3(100, 100, 0));
        const Vec2 b = opx_camera_world_to_screen(&cam, vec3(100 + w.x * 10, 100 + w.y * 10, 0));
        CHECK(vec2_dot(vec2_norm(vec2_sub(b, a)), ways[i]) > 0.999f);
    }
    cam.projection = OPX_PROJ_FLAT;
    CHECK(opx_camera_turn(&cam, vec2(1, 0)).x == 1);
    cam.projection = OPX_PROJ_ISO;

    // In front of the block is over it, behind it is under
    const float block = 10 + 3 * 0.001f;                          // see draw_one in tilemap_draw.c
    CHECK(opx_camera_depth(&cam, vec3(5.5f * 32, 6.3f * 32, 0)) > block && opx_camera_depth(&cam, vec3(6.3f * 32, 5.5f * 32, 0)) > block);
    CHECK(opx_camera_depth(&cam, vec3(5.5f * 32, 4.7f * 32, 0)) < block && opx_camera_depth(&cam, vec3(4.7f * 32, 5.5f * 32, 0)) < block);
    CHECK(opx_camera_depth(&cam, vec3(5.5f * 32, 5.5f * 32, 3)) > block);   // on top of it
    opx_tilemap_destroy(&map);
}

static void test_iso_scene(void) {
    static OPXScene s;
    CHECK(opx_scene_parse(&s, "court", "{\"tilemap\":\"m.json\",\"mode\":\"isometric\",\"ambient\":[40,50,90]}"));
    CHECK(s.mode == OPX_SCENE_ISOMETRIC);
    CHECK(opx_scene_parse(&s, "flat", "{\"tilemap\":\"m.json\"}") && s.mode != OPX_SCENE_ISOMETRIC);
    CHECK(!opx_scene_parse(&s, "x", "{\"tilemap\":\"m.json\",\"mode\":\"sideways\"}"));
}

static void test_popups_and_tunes(void) {
    OpxiumEngine* e = calloc(1, sizeof(OpxiumEngine));
    if (!e) { CHECK(e != NULL); return; }
    for (int i = 0; i < OPX_MAX_POPUPS + 5; i++) opx_popup(e, vec3(0, 0, 0), i < 10 ? "old" : "new", NULL);
    CHECK(e->popupCount == OPX_MAX_POPUPS && strcmp(e->popups[4].text, "old") == 0 && strcmp(e->popups[5].text, "new") == 0);
    opx_popup(e, vec3(0, 0, 0), "", NULL);
    opx_popup(e, vec3(0, 0, 0), "long", &(OPXPopupStyle){.seconds = 5});
    opx_popups_update(e, 1);
    CHECK(e->popupCount == 1 && strcmp(e->popups[0].text, "long") == 0);

    static float a = 2, b = 3;
    opx_tune(e, "hero/speed", &a, 0, 10);
    opx_tune(e, "hero/speed", &b, 0, 10);                         // again: the new place
    CHECK(e->debug.tuneCount == 1 && e->debug.tunes[0].value == &b && e->debug.tunes[0].start == 3);
    e->debug.speed = 1;
    CHECK(opx_debug_time(e, 0.5f) == 0.5f);
    opx_debug_line(e, vec2(0, 0), vec2(1, 1), 0xFFFFFF);
    CHECK(e->debug.lineCount == 0);                               // shut
    opx_debug_open(e, true);
    opx_debug_box(e, (OPXRect){0, 0, 4, 4}, 0xFF0000);
    opx_debug_text(e, vec3(0, 0, 0), "%d", 5);
    CHECK(e->debug.lineCount == 4 && e->debug.wordCount == 1 && strcmp(e->debug.words[0].text, "5") == 0);
    e->debug.stopped = true;
    CHECK(opx_debug_time(e, 0.5f) == 0);
    e->debug.step = true;
    CHECK(opx_debug_time(e, 0.5f) > 0 && opx_debug_time(e, 0.5f) == 0);
    opx_debug_open(e, false);
    CHECK(opx_debug_time(e, 0.5f) == 0.5f && !opx_loading(e) && opx_loading_progress(e) == 1);
    opx_debug_free(e);
    free(e);
}

int main(void) {
    test_light_shape();
    test_iso_camera();
    test_iso_scene();
    test_popups_and_tunes();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
