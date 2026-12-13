// Unit tests for tile raycasts, line of sight and picking
#include "opxium/opxium.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

#define TS 10.0f

static void test_flat(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 10, 10, TS);
    opx_tilemap_at(&map, 5, 3)->flags = OPX_TILE_BLOCKED;
    opx_tilemap_at(&map, 2, 7)->flags = OPX_TILE_HAZARD;
    OPXRayHit hit;

    // Left to right into the wall
    CHECK(opx_tilemap_raycast(&map, vec2(5, 35), vec2(95, 35), OPX_TILE_BLOCKED, &hit));
    CHECK(hit.tile.x == 5 && hit.tile.y == 3 && hit.before.x == 4 && hit.before.y == 3);
    CHECK(near(hit.point.x, 50) && near(hit.point.y, 35) && near(hit.distance, 45));
    CHECK(hit.normal.x == -1 && hit.normal.y == 0);

    // From below
    CHECK(opx_tilemap_raycast(&map, vec2(55, 95), vec2(55, 5), OPX_TILE_BLOCKED, &hit));
    CHECK(near(hit.point.y, 40) && hit.normal.y == 1);

    // Too short, another row, another flag
    CHECK(!opx_tilemap_raycast(&map, vec2(5, 35), vec2(49, 35), OPX_TILE_BLOCKED, &hit));
    CHECK(!opx_tilemap_raycast(&map, vec2(5, 25), vec2(95, 25), OPX_TILE_BLOCKED, NULL));
    CHECK(!opx_tilemap_raycast(&map, vec2(5, 75), vec2(95, 75), OPX_TILE_BLOCKED, NULL));
    CHECK(opx_tilemap_raycast(&map, vec2(5, 75), vec2(95, 75), OPX_TILE_BLOCKED | OPX_TILE_HAZARD, NULL));

    // Starting inside
    CHECK(opx_tilemap_raycast(&map, vec2(55, 35), vec2(95, 35), OPX_TILE_BLOCKED, &hit));
    CHECK(hit.distance == 0 && hit.normal.x == 0 && hit.before.x == 5);

    // From far outside, through the map; and lines that miss it
    CHECK(opx_tilemap_raycast(&map, vec2(-1e7f, 35), vec2(1e7f, 35), OPX_TILE_BLOCKED, &hit));
    CHECK(hit.tile.x == 5);
    CHECK(!opx_tilemap_raycast(&map, vec2(-50, -5), vec2(200, -5), OPX_TILE_BLOCKED, NULL));
    CHECK(!opx_tilemap_raycast(&map, vec2(200, 35), vec2(300, 35), OPX_TILE_BLOCKED, NULL));
    CHECK(!opx_tilemap_raycast(&map, vec2(NAN, 35), vec2(300, 35), OPX_TILE_BLOCKED, NULL));
    CHECK(!opx_tilemap_raycast(&map, vec2(5, 5), vec2(5, 5), OPX_TILE_BLOCKED, NULL));

    // Entering straight into a blocked edge tile
    opx_tilemap_at(&map, 0, 5)->flags = OPX_TILE_BLOCKED;
    CHECK(opx_tilemap_raycast(&map, vec2(-20, 55), vec2(50, 55), OPX_TILE_BLOCKED, &hit));
    CHECK(hit.tile.x == 0 && hit.normal.x == -1 && near(hit.point.x, 0) && near(hit.distance, 20));
    opx_tilemap_destroy(&map);
}

static void test_corners(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 4, 4, TS);
    Vec2 a = vec2(15, 15), b = vec2(25, 25);   // exactly through the corner between four tiles
    opx_tilemap_at(&map, 2, 1)->flags = OPX_TILE_BLOCKED;
    CHECK(!opx_tilemap_raycast(&map, a, b, OPX_TILE_BLOCKED, NULL));   // squeezes past one
    opx_tilemap_at(&map, 1, 2)->flags = OPX_TILE_BLOCKED;
    CHECK(opx_tilemap_raycast(&map, a, b, OPX_TILE_BLOCKED, NULL));    // not between two
    CHECK(opx_tilemap_raycast(&map, b, a, OPX_TILE_BLOCKED, NULL));
    opx_tilemap_destroy(&map);
}

static const uint8_t SLOPES = OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_DOWN;

static void test_slopes(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 10, 10, TS);
    opx_tilemap_at(&map, 5, 5)->flags = OPX_TILE_SLOPE_UP;          // "/" from (50,60) to (60,50)
    OPXRayHit hit;

    // Straight down onto the middle, and along the row into the surface
    CHECK(opx_tilemap_raycast(&map, vec2(55, 5), vec2(55, 95), SLOPES, &hit));
    CHECK(near(hit.point.y, 55) && near(hit.normal.x, -0.70711f) && near(hit.normal.y, -0.70711f));
    CHECK(opx_tilemap_raycast(&map, vec2(5, 52), vec2(95, 52), SLOPES, &hit));
    CHECK(near(hit.point.x, 58) && near(hit.distance, 53) && hit.tile.x == 5 && hit.before.x == 4);
    // Through the open corner, above the surface: nothing is hit. From the high side it is a wall.
    CHECK(!opx_tilemap_raycast(&map, vec2(45, 56), vec2(56, 45), SLOPES, NULL));
    CHECK(opx_tilemap_raycast(&map, vec2(95, 55), vec2(5, 55), SLOPES, &hit));
    CHECK(near(hit.point.x, 60) && hit.normal.x == 1);
    CHECK(opx_tilemap_raycast(&map, vec2(55, 95), vec2(55, 5), SLOPES, &hit) && near(hit.point.y, 60) && hit.normal.y == 1);
    // Sliding exactly along the surface is not a hit, and neither is a flag that was not asked for
    CHECK(!opx_tilemap_raycast(&map, vec2(45, 65), vec2(65, 45), SLOPES, NULL));
    CHECK(!opx_tilemap_raycast(&map, vec2(55, 5), vec2(55, 95), OPX_TILE_BLOCKED, NULL));
    // Starting in the ground
    CHECK(opx_tilemap_raycast(&map, vec2(58, 58), vec2(58, 5), SLOPES, &hit) && hit.distance == 0);

    // The high half of a gentle slope down: from 50 at its left to 55 at its right
    opx_tilemap_at(&map, 5, 5)->flags = OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_HIGH;
    CHECK(opx_tilemap_raycast(&map, vec2(58, 5), vec2(58, 95), SLOPES, &hit));
    CHECK(near(hit.point.y, 54) && near(hit.normal.x, 0.44721f) && near(hit.normal.y, -0.89443f));
    // Seen from above a slope is nothing special
    CHECK(!opx_tilemap_raycast_height(&map, vec3(5, 55, 0.5f), vec3(95, 55, 0.5f), 0, NULL));
    opx_tilemap_destroy(&map);
}

// Is this point in solid ground, slopes included?
static bool in_ground(const OPXTilemap* map, float x, float y) {
    int tx = (int)floorf(x), ty = (int)floorf(y);
    const OPXTile* t = opx_tilemap_at(map, tx, ty);
    float left, right;
    if (!t) return false;
    if (!opx_tile_slope(t->flags, &left, &right)) return (t->flags & OPX_TILE_BLOCKED) != 0;
    return (float)(ty + 1) - y < left + (right - left) * (x - (float)tx) - 0.001f;
}

static void test_slopes_against_sampling(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 24, 24, 1.0f);
    srand(11);
    static const uint8_t kinds[] = {OPX_TILE_BLOCKED, OPX_TILE_SLOPE_UP, OPX_TILE_SLOPE_DOWN,
        OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_LOW, OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_HIGH,
        OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_LOW, OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_HIGH};
    for (int i = 0; i < 24 * 24; i++) map.tiles[i].flags = rand() % 4 == 0 ? kinds[rand() % 7] : 0;
    int late = 0, early = 0;
    for (int r = 0; r < 4000; r++) {
        Vec2 from = vec2(rand() % 2600 / 100.0f - 1, rand() % 2600 / 100.0f - 1);
        Vec2 to = vec2(rand() % 2600 / 100.0f - 1, rand() % 2600 / 100.0f - 1), way = vec2_sub(to, from);
        OPXRayHit hit;
        bool got = opx_tilemap_raycast(&map, from, to, (uint8_t)(OPX_TILE_BLOCKED | SLOPES), &hit);
        float length = vec2_len(way), first = -1;
        for (int i = 0; i < 20000 && first < 0; i++) {
            float t = i / 20000.0f;
            if (in_ground(&map, from.x + way.x * t, from.y + way.y * t)) first = t * length;
        }
        if (first >= 0 && (!got || hit.distance > first + 0.01f)) late++;
        // A hit must have ground right behind it
        if (got && length > 0.1f) {
            bool ground = false;
            for (int i = 0; i <= 20; i++) {
                Vec2 p = vec2_add(from, vec2_scale(way, (hit.distance + (float)i * 0.001f) / length));
                for (int k = 0; k < 9; k++)   // and around it, for hits that only clip a corner
                    ground = ground || in_ground(&map, p.x + (float)(k % 3 - 1) * 0.004f, p.y + (float)(k / 3 - 1) * 0.004f);
            }
            if (!ground) early++;
        }
    }
    CHECK(late == 0);
    CHECK(early == 0);
    opx_tilemap_destroy(&map);
}

// Every ray must agree with simply sampling many points along it
static void test_against_sampling(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 24, 24, 1.0f);
    srand(5);
    for (int i = 0; i < 24 * 24; i++) {
        map.tiles[i].flags = rand() % 5 == 0 ? OPX_TILE_BLOCKED : 0;
        map.tiles[i].height = (uint8_t)(rand() % 3);
    }
    int wrong = 0;
    for (int r = 0; r < 4000; r++) {
        Vec3 from = vec3(rand() % 2600 / 100.0f - 1, rand() % 2600 / 100.0f - 1, rand() % 400 / 100.0f);
        Vec3 to = vec3(rand() % 2600 / 100.0f - 1, rand() % 2600 / 100.0f - 1, rand() % 400 / 100.0f);
        bool useHeight = r & 1;
        OPXRayHit hit;
        bool got = useHeight ? opx_tilemap_raycast_height(&map, from, to, 0, &hit)
                             : opx_tilemap_raycast(&map, vec2(from.x, from.y), vec2(to.x, to.y), OPX_TILE_BLOCKED, &hit);
        float length = hypotf(to.x - from.x, to.y - from.y), first = -1;
        for (int i = 0; i < 20000 && first < 0; i++) {   // not the very end: only touching an edge is no hit
            float t = i / 20000.0f, z = from.z + (to.z - from.z) * t;
            const OPXTile* tile = opx_tilemap_at(&map, (int)floorf(from.x + (to.x - from.x) * t),
                                                 (int)floorf(from.y + (to.y - from.y) * t));
            if (tile && (useHeight ? z < tile->height - 0.001f : (tile->flags & OPX_TILE_BLOCKED) != 0)) first = t * length;
        }
        // Sampling can step over a clipped corner, so only a hit it found and we did not is an error
        if (first >= 0 && (!got || hit.distance > first + 0.01f)) wrong++;
        if (got && first >= 0 && hit.distance < first - 0.01f) {
            const OPXTile* t = opx_tilemap_at(&map, hit.tile.x, hit.tile.y);
            if (!(useHeight ? t->height > 0 : (t->flags & OPX_TILE_BLOCKED) != 0)) wrong++;
        }
    }
    CHECK(wrong == 0);
    opx_tilemap_destroy(&map);
}

static void test_heights(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 10, 3, TS);
    opx_tilemap_at(&map, 5, 1)->height = 2;
    opx_tilemap_at(&map, 2, 1)->flags = OPX_TILE_BLOCKED;   // water
    OPXRayHit hit;

    CHECK(opx_tilemap_raycast_height(&map, vec3(5, 15, 1), vec3(95, 15, 1), 0, &hit));
    CHECK(hit.tile.x == 5 && near(hit.point.z, 1) && hit.normal.x == -1);
    CHECK(!opx_tilemap_raycast_height(&map, vec3(5, 15, 2.5f), vec3(95, 15, 2.5f), 0, NULL));   // over it

    // Coming down onto the top
    CHECK(opx_tilemap_raycast_height(&map, vec3(50, 15, 3), vec3(60, 15, 1), 0, &hit));
    CHECK(hit.tile.x == 5 && hit.normal.z == 1 && near(hit.point.z, 2) && near(hit.point.x, 55));
    // Straight down
    CHECK(opx_tilemap_raycast_height(&map, vec3(55, 15, 5), vec3(55, 15, 0), 0, &hit));
    CHECK(near(hit.point.z, 2) && hit.distance == 0);

    OPXTileCoord a = {1, 1}, b = {8, 1}, hill = {5, 1};
    CHECK(!opx_tilemap_line_of_sight(&map, a, b, 1, 0) && !opx_tilemap_line_of_sight(&map, b, a, 1, 0));
    CHECK(opx_tilemap_line_of_sight(&map, a, b, 2.5f, 0));
    CHECK(opx_tilemap_line_of_sight(&map, a, hill, 1, 0) && opx_tilemap_line_of_sight(&map, hill, b, 1, 0));
    CHECK(opx_tilemap_line_of_sight(&map, (OPXTileCoord){0, 0}, (OPXTileCoord){9, 0}, 0, 0));  // flat, eyes on the ground
    CHECK(!opx_tilemap_line_of_sight(&map, a, hill, 1, OPX_TILE_BLOCKED));
    CHECK(!opx_tilemap_line_of_sight(&map, a, (OPXTileCoord){20, 1}, 1, 0));
    opx_tilemap_destroy(&map);
}

static void test_pick(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 12, 12, 16.0f);
    opx_tilemap_at(&map, 6, 6)->height = 2;
    OPXCamera cam = opx_camera_default();
    cam.position = vec2(96, 96);
    cam.zoom = 2;
    cam.viewW = 800;
    cam.viewH = 600;

    const OPXProjection kinds[3] = {OPX_PROJ_FLAT, OPX_PROJ_TOPDOWN_25D, OPX_PROJ_ISO};
    for (int k = 0; k < 3; k++) {
        cam.projection = kinds[k];
        // The middle of every tile's top picks that tile (nothing here hides another's middle)
        for (int y = 0; y < 12; y++) {
            for (int x = 0; x < 12; x++) {
                Vec2 c = opx_tilemap_tile_center(&map, (OPXTileCoord){x, y});
                float z = opx_tilemap_at(&map, x, y)->height;
                OPXTileCoord got = {-1, -1};
                bool hidden = kinds[k] != OPX_PROJ_FLAT && z == 0 && x >= 5 && x <= 6 && y >= 5 && y <= 6;
                if (hidden) continue;
                CHECK(opx_tilemap_pick(&map, &cam, opx_camera_world_to_screen(&cam, vec3(c.x, c.y, z)), &got));
                CHECK(got.x == x && got.y == y);
            }
        }
    }
    cam.projection = OPX_PROJ_TOPDOWN_25D;   // the cliff face belongs to the raised tile
    OPXTileCoord got;
    Vec2 face = opx_camera_world_to_screen(&cam, vec3(6.5f * 16, 7 * 16 - 1, 0.5f));
    CHECK(opx_tilemap_pick(&map, &cam, face, &got) && got.x == 6 && got.y == 6);
    CHECK(!opx_tilemap_pick(&map, &cam, vec2(-5000, 0), &got));
    opx_tilemap_destroy(&map);
}

int main(void) {
    test_flat();
    test_corners();
    test_against_sampling();
    test_slopes();
    test_slopes_against_sampling();
    test_heights();
    test_pick();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
