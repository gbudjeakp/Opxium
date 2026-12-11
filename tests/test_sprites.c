// Unit tests for sprite sheets, animation, the camera and sprite draw order (no GPU needed)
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

static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

static void test_sheet(void) {
    // Kenney's "tilemap.png" style: 16 px cells with 1 px between them
    OPXSpriteSheet sheet = opx_sheet_make(203, 186, 16, 16, 1);
    CHECK(sheet.columns == 12 && sheet.rows == 11);
    CHECK(opx_sheet_frame_count(&sheet) == 132);

    OPXRect r = opx_sheet_frame(&sheet, 13); // column 1, row 1
    CHECK(near(r.x, 17) && near(r.y, 17) && near(r.w, 16) && near(r.h, 16));

    r = opx_sheet_frame(&sheet, 132);
    CHECK(r.w == 0 && r.h == 0);             // past the end
    r = opx_sheet_frame(&sheet, -1);
    CHECK(r.w == 0 && r.h == 0);

    sheet = opx_sheet_make(64, 32, 0, 16, 0);  // invalid cell size
    CHECK(opx_sheet_frame_count(&sheet) == 0);
}

static void test_animation(void) {
    OPXAnimator a = {0};
    CHECK(opx_anim_frame(&a) == 0);            // nothing playing yet

    OPXAnimClip walk = opx_anim_clip(4, 3, 10.0f, true); // frames 4, 5, 6 at 10 fps
    opx_anim_play(&a, walk);
    CHECK(opx_anim_frame(&a) == 4);
    opx_anim_update(&a, 0.11f);
    CHECK(opx_anim_frame(&a) == 5);
    opx_anim_update(&a, 0.1f);
    CHECK(opx_anim_frame(&a) == 6);
    opx_anim_update(&a, 0.1f);                 // 0.31 s: wraps to the start
    CHECK(opx_anim_frame(&a) == 4);

    // Playing the same clip again must not restart it
    opx_anim_update(&a, 0.1f);
    int before = opx_anim_frame(&a);
    opx_anim_play(&a, walk);
    CHECK(opx_anim_frame(&a) == before);

    // A different clip does restart
    OPXAnimClip jump = opx_anim_clip(10, 2, 5.0f, false);
    opx_anim_play(&a, jump);
    CHECK(opx_anim_frame(&a) == 10 && !a.finished);
    opx_anim_update(&a, 0.25f);
    CHECK(opx_anim_frame(&a) == 11);
    opx_anim_update(&a, 5.0f);                 // a non-looping clip holds its last frame
    CHECK(opx_anim_frame(&a) == 11 && a.finished);
    opx_anim_update(&a, 5.0f);
    CHECK(opx_anim_frame(&a) == 11);

    OPXAnimClip bad = opx_anim_clip(3, 0, 8.0f, true); // a count below 1 becomes 1
    CHECK(bad.count == 1);
}

static void test_camera(void) {
    OPXCamera cam = opx_camera_default();
    cam.viewW = 800; cam.viewH = 600;
    cam.position = vec2(100, 50);
    cam.zoom = 2.0f;

    // The camera position is shown at the screen centre
    Vec2 s = opx_camera_world_to_screen(&cam, vec3(100, 50, 0));
    CHECK(near(s.x, 400) && near(s.y, 300));
    s = opx_camera_world_to_screen(&cam, vec3(110, 60, 0));
    CHECK(near(s.x, 420) && near(s.y, 320));

    // FLAT ignores height; TOPDOWN_25D lifts things up the screen
    s = opx_camera_world_to_screen(&cam, vec3(100, 50, 3));
    CHECK(near(s.y, 300));
    cam.projection = OPX_PROJ_TOPDOWN_25D;
    cam.heightScale = 8.0f;
    s = opx_camera_world_to_screen(&cam, vec3(100, 50, 3));
    CHECK(near(s.y, 300 - 3 * 8 * 2));

    // screen_to_world undoes world_to_screen in every projection
    OPXProjection projections[3] = {OPX_PROJ_FLAT, OPX_PROJ_TOPDOWN_25D, OPX_PROJ_ISO};
    for (int i = 0; i < 3; i++) {
        cam.projection = projections[i];
        Vec3 w = vec3(123.0f, 77.0f, 2.0f);
        Vec2 back = opx_camera_screen_to_world(&cam, opx_camera_world_to_screen(&cam, w), w.z);
        CHECK(near(back.x, w.x) && near(back.y, w.y));
    }

    // ISO: stepping one tile east moves right and down by half a diamond
    cam.projection = OPX_PROJ_ISO;
    cam.tileSize = 16; cam.isoTileW = 64; cam.isoTileH = 32; cam.zoom = 1; cam.position = vec2(0, 0);
    Vec2 origin = opx_camera_world_to_screen(&cam, vec3(0, 0, 0));
    Vec2 east   = opx_camera_world_to_screen(&cam, vec3(16, 0, 0));
    Vec2 south  = opx_camera_world_to_screen(&cam, vec3(0, 16, 0));
    CHECK(near(east.x - origin.x, 32) && near(east.y - origin.y, 16));
    CHECK(near(south.x - origin.x, -32) && near(south.y - origin.y, 16));

    // Depth: things further down the screen are in front
    cam.projection = OPX_PROJ_FLAT;
    CHECK(opx_camera_depth(&cam, vec3(0, 20, 0)) > opx_camera_depth(&cam, vec3(0, 10, 0)));
    cam.projection = OPX_PROJ_ISO;
    CHECK(opx_camera_depth(&cam, vec3(16, 16, 0)) > opx_camera_depth(&cam, vec3(16, 0, 0)));
}

static void test_camera_follow_clamp(void) {
    OPXCamera cam = opx_camera_default();
    cam.viewW = 200; cam.viewH = 100;

    opx_camera_follow(&cam, vec2(100, 0), 0.016f, 0.0f);   // speed 0 snaps
    CHECK(near(cam.position.x, 100));

    cam.position = vec2(0, 0);
    opx_camera_follow(&cam, vec2(100, 0), 0.1f, 8.0f);
    CHECK(cam.position.x > 0 && cam.position.x < 100);
    for (int i = 0; i < 200; i++) opx_camera_follow(&cam, vec2(100, 0), 0.1f, 8.0f);
    CHECK(near(cam.position.x, 100));

    // The view (200 x 100) must stay inside a 400 x 300 map
    cam.position = vec2(-50, 1000);
    opx_camera_clamp(&cam, vec2(0, 0), vec2(400, 300));
    CHECK(near(cam.position.x, 100) && near(cam.position.y, 250));

    // A map smaller than the view is centred
    opx_camera_clamp(&cam, vec2(0, 0), vec2(100, 50));
    CHECK(near(cam.position.x, 50) && near(cam.position.y, 25));
}

static void test_draw_order(void) {
    OPXSpriteDraw a = opx_sprite(OPX_INVALID_TEXTURE, 0, 0);
    OPXSpriteDraw b = a;

    a.layer = OPX_LAYER_OBJECTS; b.layer = OPX_LAYER_GROUND;
    CHECK(opx_sprite_compare(&a, 0, &b, 1) > 0);       // layer wins over depth and order
    b.layer = OPX_LAYER_OBJECTS;
    a.depth = 5; b.depth = 9;
    CHECK(opx_sprite_compare(&a, 7, &b, 0) < 0);       // smaller depth goes first
    b.depth = 5;
    CHECK(opx_sprite_compare(&a, 0, &b, 1) < 0);       // ties keep submission order
    CHECK(opx_sprite_compare(&a, 1, &b, 0) > 0);

    OPXSpriteSheet sheet = opx_sheet_make(32, 16, 16, 16, 0);
    OPXSpriteDraw f = opx_sprite_frame(OPX_INVALID_TEXTURE, &sheet, 1, 10, 20, 3.0f);
    CHECK(near(f.src.x, 16) && near(f.size.x, 48) && near(f.size.y, 48));
    CHECK(f.color[0] == 255 && f.color[3] == 255);
}

static void test_visible_range(void) {
    OPXTilemap map;
    CHECK(opx_tilemap_create(&map, 100, 100, 16.0f));
    OPXCamera cam = opx_camera_default();
    cam.viewW = 320; cam.viewH = 160;
    cam.position = vec2(800, 800); // middle of the map

    int x0, y0, x1, y1;
    opx_tilemap_visible_range(&map, &cam, &x0, &y0, &x1, &y1);
    CHECK(x0 <= 40 && x1 >= 60);   // 320 px of view is 20 tiles wide, centred on tile 50
    CHECK(x1 - x0 < 30);           // but not the whole map
    CHECK(y0 <= 45 && y1 >= 55);

    cam.position = vec2(-5000, -5000); // looking at nothing
    opx_tilemap_visible_range(&map, &cam, &x0, &y0, &x1, &y1);
    CHECK(x0 > x1 || y0 > y1 || (x0 == 0 && y0 == 0));
    opx_tilemap_destroy(&map);
}

int main(void) {
    test_sheet();
    test_animation();
    test_camera();
    test_camera_follow_clamp();
    test_draw_order();
    test_visible_range();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
