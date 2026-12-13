// Unit tests for the two gravity APIs: 2.5D bodies (body25.h) and side-view platformer bodies
// (platformer.h). No GPU or window needed.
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

static bool near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

#define DT (1.0f / 60.0f)

// ── 2.5D ──────────────────────────────────────────────────────────────────────

// 10 x 10 map, 16 units per tile. Height-2 plateau at x 4..6, y 4..6; a height-1 step at
// x 7, y 4..6; water (blocked) at column 0.
static OPXTilemap make_map25(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 10, 10, 16.0f);
    for (int y = 4; y <= 6; y++) {
        for (int x = 4; x <= 6; x++) opx_tilemap_at(&map, x, y)->height = 2;
        opx_tilemap_at(&map, 7, y)->height = 1;
    }
    for (int y = 0; y < 10; y++) opx_tilemap_at(&map, 0, y)->flags = OPX_TILE_BLOCKED;
    return map;
}

static void run25(const OPXTilemap* map, OPXBody25* b, const OPXBody25Config* cfg, int steps) {
    for (int i = 0; i < steps; i++) opx_body25_step(map, b, cfg, DT);
}

static void test_body25_falls_and_lands(void) {
    OPXTilemap map = make_map25();
    OPXBody25Config cfg = opx_body25_default_config();
    OPXBody25 b = opx_body25_make(vec2(40, 40), 3.0f, vec2(5, 5));   // tile (2,2), height 0, in the air

    opx_body25_step(&map, &b, &cfg, DT);
    CHECK(!b.grounded && b.z < 3.0f && b.vz < 0.0f);

    bool sawLanding = false;
    for (int i = 0; i < 120; i++) {
        opx_body25_step(&map, &b, &cfg, DT);
        if (b.justLanded) sawLanding = true;
    }
    CHECK(b.grounded && near(b.z, 0.0f, 0.0001f) && b.vz == 0.0f);
    CHECK(sawLanding);

    // Standing still stays grounded and does not report a landing every frame
    opx_body25_step(&map, &b, &cfg, DT);
    CHECK(b.grounded && !b.justLanded);
    opx_tilemap_destroy(&map);
}

static void test_body25_jump_height(void) {
    OPXTilemap map = make_map25();
    OPXBody25Config cfg = opx_body25_default_config();
    OPXBody25 b = opx_body25_make(vec2(40, 40), 0.0f, vec2(5, 5));
    run25(&map, &b, &cfg, 5);
    CHECK(b.grounded);

    CHECK(!opx_body25_jump(&b, &cfg, 0.0f));          // a zero-height jump is refused
    CHECK(opx_body25_jump(&b, &cfg, 1.5f));
    CHECK(!opx_body25_jump(&b, &cfg, 1.5f));          // already in the air

    float peak = 0.0f;
    for (int i = 0; i < 120; i++) {
        opx_body25_step(&map, &b, &cfg, DT);
        if (b.z > peak) peak = b.z;
    }
    CHECK(near(peak, 1.5f, 0.1f));
    CHECK(b.grounded && near(b.z, 0.0f, 0.0001f));
    opx_tilemap_destroy(&map);
}

static void test_body25_walls_and_ledges(void) {
    OPXTilemap map = make_map25();
    OPXBody25Config cfg = opx_body25_default_config();

    // Walking into the height-2 plateau from the ground is blocked: it is taller than the reach
    OPXBody25 b = opx_body25_make(vec2(56, 80), 0.0f, vec2(5, 5));    // tile (3,5)
    b.velocity = vec2(60, 0);
    run25(&map, &b, &cfg, 60);
    CHECK(b.position.x < 4 * 16.0f - 5.0f + 0.1f);                    // stopped at the plateau's edge
    CHECK(b.z == 0.0f && b.grounded);

    // A jump that peaks above the plateau lets the body climb on and land on top of it
    b = opx_body25_make(vec2(56, 80), 0.0f, vec2(5, 5));
    run25(&map, &b, &cfg, 3);
    CHECK(opx_body25_jump(&b, &cfg, 2.6f));
    b.velocity = vec2(60, 0);
    run25(&map, &b, &cfg, 60);
    CHECK(b.grounded && near(b.z, 2.0f, 0.0001f));
    CHECK(b.position.x > 4 * 16.0f);

    // Walking off the far side drops to the ground; the fall takes time instead of snapping
    b = opx_body25_make(vec2(5 * 16 + 8, 80), 2.0f, vec2(5, 5));       // on the plateau
    b.velocity = vec2(60, 0);
    run25(&map, &b, &cfg, 3);
    CHECK(b.grounded && b.z == 2.0f);
    bool fell = false;
    for (int i = 0; i < 90; i++) {
        opx_body25_step(&map, &b, &cfg, DT);
        if (!b.grounded && b.z < 2.0f) fell = true;
    }
    CHECK(fell);
    CHECK(b.position.x > 7 * 16.0f - 5.0f);   // past the plateau and the step, so down on the flat

    // Water (a blocked tile) is a wall
    b = opx_body25_make(vec2(24, 80), 0.0f, vec2(5, 5));
    b.velocity = vec2(-100, 0);
    run25(&map, &b, &cfg, 60);
    CHECK(b.position.x >= 16.0f + 5.0f - 0.01f);
    opx_tilemap_destroy(&map);
}

static void test_body25_step_height(void) {
    OPXTilemap map = make_map25();
    OPXBody25Config cfg = opx_body25_default_config();

    // The height-1 step (column 7) cannot be walked up from the east with the default reach (0.6)...
    OPXBody25 b = opx_body25_make(vec2(8 * 16 + 8, 80), 0.0f, vec2(5, 5));
    b.velocity = vec2(-60, 0);
    run25(&map, &b, &cfg, 60);
    CHECK(b.z == 0.0f && b.position.x >= 8 * 16.0f + 5.0f - 0.01f);

    // ...but can be with a reach of one level, and the body then stands on it
    cfg.stepHeight = 1.0f;
    b = opx_body25_make(vec2(8 * 16 + 8, 80), 0.0f, vec2(5, 5));
    b.velocity = vec2(-60, 0);
    run25(&map, &b, &cfg, 15);                 // 15 units: onto the step, not yet at the plateau
    CHECK(b.grounded && near(b.z, 1.0f, 0.0001f));

    // Stepping down a small ledge sticks to the ground instead of hopping
    b.velocity = vec2(60, 0);
    float minVz = 0.0f;
    for (int i = 0; i < 60; i++) {
        opx_body25_step(&map, &b, &cfg, DT);
        if (b.vz < minVz) minVz = b.vz;
    }
    CHECK(b.grounded && b.z == 0.0f && b.position.x > 8 * 16.0f);
    CHECK(minVz > -1.0f);                      // no free fall
    opx_tilemap_destroy(&map);
}

// ── Side view ─────────────────────────────────────────────────────────────────

// 12 columns x 10 rows, 16 units per tile. Floor on row 8 for columns 0..9 (a pit at 10..11),
// a wall on column 9 above the floor (rows 5..7), a one-way platform on row 5, columns 3..5,
// and a solid ceiling block at column 7, row 3.
static OPXTilemap make_side_map(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 12, 10, 16.0f);
    for (int x = 0; x <= 9; x++) opx_tilemap_at(&map, x, 8)->flags = OPX_TILE_BLOCKED;
    for (int y = 5; y <= 7; y++) opx_tilemap_at(&map, 9, y)->flags = OPX_TILE_BLOCKED;
    for (int x = 3; x <= 5; x++) opx_tilemap_at(&map, x, 5)->flags = OPX_TILE_ONEWAY;
    opx_tilemap_at(&map, 7, 3)->flags = OPX_TILE_BLOCKED;
    return map;
}

static void runp(const OPXTilemap* map, OPXPlatformBody* b, const OPXPlatformConfig* cfg, int steps) {
    for (int i = 0; i < steps; i++) opx_platformer_step(map, b, cfg, DT);
}

static void test_platformer_gravity_and_floor(void) {
    OPXTilemap map = make_side_map();
    OPXPlatformConfig cfg = opx_platformer_default_config(map.tileSize);
    OPXPlatformBody b = opx_platformer_make(vec2(24, 40), vec2(5, 7));

    opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(!b.grounded && b.velocity.y > 0.0f);
    bool landed = false;
    for (int i = 0; i < 120; i++) {
        opx_platformer_step(&map, &b, &cfg, DT);
        if (b.justLanded) landed = true;
    }
    CHECK(landed && b.grounded);
    CHECK(near(b.position.y, 8 * 16.0f - 7.0f, 0.01f));   // resting on top of row 8
    opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.grounded && !b.justLanded);
    opx_tilemap_destroy(&map);
}

static void test_platformer_walls(void) {
    OPXTilemap map = make_side_map();
    OPXPlatformConfig cfg = opx_platformer_default_config(map.tileSize);
    OPXPlatformBody b = opx_platformer_make(vec2(100, 8 * 16.0f - 7.0f), vec2(5, 7));
    runp(&map, &b, &cfg, 3);

    b.velocity.x = 120;                                   // run right into the wall at column 9
    runp(&map, &b, &cfg, 60);
    CHECK(near(b.position.x, 9 * 16.0f - 5.0f, 0.01f));
    CHECK(b.hitWallRight && !b.hitWallLeft && b.grounded);

    b.velocity.x = -400;                                  // and back to the left edge of the map
    runp(&map, &b, &cfg, 120);
    CHECK(near(b.position.x, 5.0f, 0.01f) && b.hitWallLeft);
    opx_tilemap_destroy(&map);
}

static void test_platformer_jump(void) {
    OPXTilemap map = make_side_map();
    OPXPlatformConfig cfg = opx_platformer_default_config(map.tileSize);
    cfg.jumpHeight = 40.0f;
    OPXPlatformBody b = opx_platformer_make(vec2(100, 8 * 16.0f - 7.0f), vec2(5, 7));
    runp(&map, &b, &cfg, 3);
    float floorY = b.position.y;

    opx_platformer_press_jump(&b, &cfg);
    float peak = 0.0f;
    bool jumped = false;
    for (int i = 0; i < 120; i++) {
        opx_platformer_step(&map, &b, &cfg, DT);
        if (b.justJumped) jumped = true;
        if (floorY - b.position.y > peak) peak = floorY - b.position.y;
    }
    CHECK(jumped);
    CHECK(near(peak, 40.0f, 3.0f));
    CHECK(b.grounded && near(b.position.y, floorY, 0.01f));

    // Releasing early gives a shorter hop
    opx_platformer_press_jump(&b, &cfg);
    runp(&map, &b, &cfg, 6);
    opx_platformer_release_jump(&b, &cfg);
    float shortPeak = 0.0f;
    for (int i = 0; i < 120; i++) {
        opx_platformer_step(&map, &b, &cfg, DT);
        if (floorY - b.position.y > shortPeak) shortPeak = floorY - b.position.y;
    }
    CHECK(shortPeak < peak - 5.0f);

    // Hitting a ceiling stops the rise
    b = opx_platformer_make(vec2(7 * 16 + 8, 8 * 16.0f - 7.0f), vec2(5, 7));
    runp(&map, &b, &cfg, 3);
    cfg.jumpHeight = 100.0f;                              // would reach the block at row 3 (y 48..64)
    opx_platformer_press_jump(&b, &cfg);
    bool hit = false;
    for (int i = 0; i < 60; i++) {
        opx_platformer_step(&map, &b, &cfg, DT);
        if (b.hitCeiling) hit = true;
    }
    CHECK(hit);
    CHECK(b.position.y - 7.0f >= 4 * 16.0f - 0.01f);      // never entered the block
    opx_tilemap_destroy(&map);
}

static void test_platformer_jump_timing(void) {
    OPXTilemap map = make_side_map();
    OPXPlatformConfig cfg = opx_platformer_default_config(map.tileSize);
    OPXPlatformBody b = opx_platformer_make(vec2(40, 8 * 16.0f - 7.0f), vec2(5, 7));
    runp(&map, &b, &cfg, 3);

    // Jump buffer: pressing just before landing still jumps on landing
    b = opx_platformer_make(vec2(40, 8 * 16.0f - 7.0f - 3.0f), vec2(5, 7));   // 3 units above the floor
    opx_platformer_press_jump(&b, &cfg);
    bool jumped = false;
    for (int i = 0; i < 20; i++) {
        opx_platformer_step(&map, &b, &cfg, DT);
        if (b.justJumped) jumped = true;
    }
    // At the start the body is in mid-air (no coyote time) so the press has to wait for landing
    CHECK(jumped);

    // A press with no ground and a long wait is forgotten
    b = opx_platformer_make(vec2(40, 20), vec2(5, 7));    // high above the floor
    opx_platformer_press_jump(&b, &cfg);
    runp(&map, &b, &cfg, 5);                              // ~0.08 s, still falling
    runp(&map, &b, &cfg, 120);                            // lands much later; the press has expired
    CHECK(b.grounded && !b.justJumped && near(b.position.y, 8 * 16.0f - 7.0f, 0.01f));

    // Coyote time: walk off the edge of the floor (the pit starts at column 10), then jump late
    cfg = opx_platformer_default_config(map.tileSize);
    b = opx_platformer_make(vec2(9 * 16 + 8, 8 * 16.0f - 7.0f), vec2(5, 7));
    // column 9 has a wall above the floor, so approach from the pit-side platform instead
    OPXTilemap map2;
    opx_tilemap_create(&map2, 12, 10, 16.0f);
    for (int x = 0; x <= 4; x++) opx_tilemap_at(&map2, x, 8)->flags = OPX_TILE_BLOCKED;
    b = opx_platformer_make(vec2(4 * 16 + 8, 8 * 16.0f - 7.0f), vec2(5, 7));
    runp(&map2, &b, &cfg, 3);
    b.velocity.x = 160;
    int guard = 0;
    while (b.grounded && guard++ < 120) opx_platformer_step(&map2, &b, &cfg, DT);
    CHECK(!b.grounded);                                    // walked off the end
    b.velocity.x = 0;
    opx_platformer_step(&map2, &b, &cfg, DT);
    opx_platformer_press_jump(&b, &cfg);                   // within 0.1 s of leaving the edge
    opx_platformer_step(&map2, &b, &cfg, DT);
    CHECK(b.justJumped);

    // ...but a press well after the grace time does nothing
    b = opx_platformer_make(vec2(4 * 16 + 8, 8 * 16.0f - 7.0f), vec2(5, 7));
    runp(&map2, &b, &cfg, 3);
    b.velocity.x = 160;
    guard = 0;
    while (b.grounded && guard++ < 120) opx_platformer_step(&map2, &b, &cfg, DT);
    b.velocity.x = 0;
    runp(&map2, &b, &cfg, 10);                             // 0.17 s past the edge
    opx_platformer_press_jump(&b, &cfg);
    opx_platformer_step(&map2, &b, &cfg, DT);
    CHECK(!b.justJumped);
    opx_tilemap_destroy(&map2);
    opx_tilemap_destroy(&map);
}

static void test_platformer_one_way(void) {
    OPXTilemap map = make_side_map();
    OPXPlatformConfig cfg = opx_platformer_default_config(map.tileSize);
    cfg.jumpHeight = 4.0f * 16.0f;                          // enough to clear the platform on row 5
    float standY = 8 * 16.0f - 7.0f;
    OPXPlatformBody b = opx_platformer_make(vec2(4 * 16 + 8, standY), vec2(5, 7));
    runp(&map, &b, &cfg, 3);

    // Jump up through the platform from below, and land on top of it
    opx_platformer_press_jump(&b, &cfg);
    runp(&map, &b, &cfg, 90);
    CHECK(b.grounded);
    CHECK(near(b.position.y, 5 * 16.0f - 7.0f, 0.01f));    // standing on the platform tile (row 5)

    // Drop down through it
    opx_platformer_drop_down(&b);
    runp(&map, &b, &cfg, 90);
    CHECK(b.grounded && near(b.position.y, standY, 0.01f));

    // Walking in from the side is not blocked by a one-way tile
    OPXTilemap map3;
    opx_tilemap_create(&map3, 8, 8, 16.0f);
    opx_tilemap_at(&map3, 4, 4)->flags = OPX_TILE_ONEWAY;
    for (int x = 0; x < 8; x++) opx_tilemap_at(&map3, x, 7)->flags = OPX_TILE_BLOCKED;
    b = opx_platformer_make(vec2(24, 4 * 16.0f + 8.0f), vec2(5, 7));    // beside the platform tile, in row 4
    cfg.gravity = 0.0f;                                     // keep it level so it stays in the platform's row
    b.velocity.x = 100;
    runp(&map3, &b, &cfg, 60);
    CHECK(b.position.x > 4 * 16.0f + 16.0f);               // passed straight through the tile
    opx_tilemap_destroy(&map3);
    opx_tilemap_destroy(&map);
}

static void test_platformer_no_tunnelling_and_pit(void) {
    OPXTilemap map = make_side_map();
    OPXPlatformConfig cfg = opx_platformer_default_config(map.tileSize);
    cfg.maxFallSpeed = 100000.0f;

    OPXPlatformBody b = opx_platformer_make(vec2(40, 20), vec2(5, 7));
    b.velocity.y = 20000.0f;                                // far faster than one tile per step
    opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.grounded && near(b.position.y, 8 * 16.0f - 7.0f, 0.01f));

    // Falling into the pit (columns 10 and 11 have no floor) takes the body out of the map
    b = opx_platformer_make(vec2(10 * 16 + 8, 6 * 16.0f), vec2(5, 7));
    cfg = opx_platformer_default_config(map.tileSize);
    runp(&map, &b, &cfg, 90);
    CHECK(!b.grounded && opx_platformer_below_map(&map, &b));
    opx_tilemap_destroy(&map);
}

static void walk25(const OPXTilemap* map, OPXBody25* b, const OPXBody25Config* cfg, Vec2 v, int steps) {
    b->velocity = v;
    run25(map, b, cfg, steps);
}

static void test_body25_ladder(void) {
    OPXTilemap map = make_map25();                            // a plateau of height 2 on tiles 4 to 6
    opx_tilemap_at(&map, 5, 6)->flags = OPX_TILE_LADDER;      // its south side, x 80 to 96, edge at y 112
    OPXBody25Config cfg = opx_body25_default_config();

    // Next to the ladder the cliff is a wall as always
    OPXBody25 b = opx_body25_make(vec2(72, 130), 0, vec2(5, 5));
    walk25(&map, &b, &cfg, vec2(0, -60), 60);
    CHECK(!b.climbing && near(b.position.y, 117, 0.01f) && b.z == 0.0f);

    // Into the ladder: up at climbSpeed, hang on when nothing is pressed, then over the top
    b = opx_body25_make(vec2(88, 130), 0, vec2(5, 5));
    walk25(&map, &b, &cfg, vec2(0, -60), 20);
    CHECK(b.climbing && b.ladder.y == -1.0f && !b.grounded);
    walk25(&map, &b, &cfg, vec2(0, 0), 60);
    float z = b.z;
    CHECK(b.climbing && z > 0.0f && z < 2.0f);
    walk25(&map, &b, &cfg, vec2(40, 0), 30);                  // sideways does nothing
    CHECK(b.climbing && b.z == z && b.position.x == 88);
    int steps = 0;
    while (b.climbing && steps++ < 200) walk25(&map, &b, &cfg, vec2(0, -60), 1);
    CHECK(near((float)steps * DT, (2.0f - z) / cfg.climbSpeed, 0.05f));
    CHECK(b.grounded && b.z == 2.0f);
    walk25(&map, &b, &cfg, vec2(0, -60), 20);
    CHECK(b.grounded && b.z == 2.0f && b.position.y < 100);

    // Back over the edge: turns around and climbs down instead of falling
    bool fell = false;
    steps = 0;
    while (b.position.y < 125 && steps++ < 300) {
        walk25(&map, &b, &cfg, vec2(0, 60), 1);
        if (!b.grounded && !b.climbing) fell = true;
        if (b.justLanded) fell = true;
    }
    CHECK(!fell && b.grounded && b.z == 0.0f && b.position.y >= 125);

    // Over an edge without a ladder it falls
    b = opx_body25_make(vec2(72, 100), 2, vec2(5, 5));
    walk25(&map, &b, &cfg, vec2(0, 60), 20);
    CHECK(!b.climbing && !b.grounded);

    // Jumping lets go, and the ladder is not grabbed again at once
    b = opx_body25_make(vec2(88, 130), 0, vec2(5, 5));
    walk25(&map, &b, &cfg, vec2(0, -60), 30);
    CHECK(b.climbing && opx_body25_jump(&b, &cfg, 0.5f) && !b.climbing);
    walk25(&map, &b, &cfg, vec2(0, 60), 5);
    CHECK(!b.climbing && b.position.y > 117);
    // A jump against it grabs it in the air
    b = opx_body25_make(vec2(88, 117), 0, vec2(5, 5));
    b.ladderTimer = 0.1f;
    run25(&map, &b, &cfg, 1);
    CHECK(opx_body25_jump(&b, &cfg, 1.2f));
    walk25(&map, &b, &cfg, vec2(0, -60), 12);
    CHECK(b.climbing && b.z > 0.5f);
    opx_tilemap_destroy(&map);
}

static void ride(const OPXTilemap* map, OPXBody25* b, const OPXBody25Config* cfg, OPXMovingPlatform25* p, Vec2 v, int steps) {
    b->velocity = v;
    for (int i = 0; i < steps; i++) {
        opx_moving_platform25_step(p, DT);
        opx_body25_step_on(map, b, cfg, p, 1, DT);
    }
}

static void test_body25_ferry(void) {
    // Water from tile 4 to 11; land on both sides
    OPXTilemap map;
    opx_tilemap_create(&map, 16, 5, 16.0f);
    for (int y = 0; y < 5; y++)
        for (int x = 4; x < 12; x++) opx_tilemap_at(&map, x, y)->flags = OPX_TILE_BLOCKED;
    OPXBody25Config cfg = opx_body25_default_config();
    OPXMovingPlatform25 ferry = opx_moving_platform25_make(vec3(80, 40, 0), vec3(176, 40, 0), vec2(16, 12), 2.0f);
    ferry.waiting = 1.0f;                                     // docked at x 64, the edge of the water
    OPXBody25 b = opx_body25_make(vec2(50, 40), 0, vec2(5, 5));

    ride(&map, &b, &cfg, &ferry, vec2(60, 0), 30);
    CHECK(b.platform == &ferry && b.grounded && near(b.position.x, 80, 1.5f));
    ride(&map, &b, &cfg, &ferry, vec2(0, 0), 90);             // under way
    CHECK(ferry.position.x > 100 && b.platform == &ferry && near(b.position.x - ferry.position.x, 0, 1.5f));

    // It cannot walk into the water, and a jump comes down on the ferry
    ride(&map, &b, &cfg, &ferry, vec2(0, 200), 10);
    CHECK(b.platform == &ferry && b.position.y <= ferry.position.y + 12.2f);
    CHECK(opx_body25_jump(&b, &cfg, 1.0f));
    ride(&map, &b, &cfg, &ferry, vec2(0, 0), 40);
    CHECK(b.grounded && b.platform == &ferry);

    // Waits at the other side, where it walks off; then the ferry leaves without it
    while (ferry.waiting <= 0.0f) ride(&map, &b, &cfg, &ferry, vec2(0, 0), 1);
    CHECK(ferry.position.x == 176);
    ride(&map, &b, &cfg, &ferry, vec2(80, 0), 40);
    CHECK(b.platform == NULL && b.grounded && b.position.x > 197);
    ride(&map, &b, &cfg, &ferry, vec2(0, 0), 90);
    float x = b.position.x;
    ride(&map, &b, &cfg, &ferry, vec2(-80, 0), 60);
    CHECK(b.position.x < x && near(b.position.x, 197, 0.1f));  // stopped at the water
    opx_tilemap_destroy(&map);
}

static void test_body25_lift(void) {
    OPXTilemap map = make_map25();                            // plateau of height 2 from x 64
    OPXBody25Config cfg = opx_body25_default_config();
    OPXMovingPlatform25 lift = opx_moving_platform25_make(vec3(56, 80, 0), vec3(56, 80, 2), vec2(8, 8), 1.0f);
    lift.waiting = 0.2f;
    OPXBody25 b = opx_body25_make(vec2(56, 80), 0, vec2(5, 5));
    int air = 0;
    for (int i = 0; i < 100; i++) {                           // up
        ride(&map, &b, &cfg, &lift, vec2(0, 0), 1);
        if (!b.grounded) air++;
        CHECK(near(b.z, lift.z, 1e-4f));
    }
    CHECK(lift.z == 2.0f && air == 0);
    ride(&map, &b, &cfg, &lift, vec2(60, 0), 20);             // off it, onto the plateau
    CHECK(b.z == 2.0f && b.platform == NULL && b.position.x > 70);
    ride(&map, &b, &cfg, &lift, vec2(0, 0), 200);             // it has gone down and come back
    CHECK(b.z == 2.0f);

    // Down with it, without leaving it
    b = opx_body25_make(vec2(56, 80), 2, vec2(5, 5));
    lift = opx_moving_platform25_make(vec3(56, 80, 2), vec3(56, 80, 0), vec2(8, 8), 0.5f);
    lift.waiting = 0.1f;
    ride(&map, &b, &cfg, &lift, vec2(0, 0), 2);
    for (int i = 0; i < 60; i++) {
        ride(&map, &b, &cfg, &lift, vec2(0, 0), 1);
        CHECK(b.grounded && near(b.z, lift.z, 1e-4f));
    }
    // Coming down over a body that is below it, it passes through
    b = opx_body25_make(vec2(56, 80), 0, vec2(5, 5));
    lift = opx_moving_platform25_make(vec3(56, 80, 2), vec3(56, 80, 1), vec2(8, 8), 0.5f);
    ride(&map, &b, &cfg, &lift, vec2(0, 0), 60);
    CHECK(b.z == 0.0f && b.platform == NULL);
    opx_tilemap_destroy(&map);
}

// Random walks on an island with ladders, a lift and a ferry: never in a cliff, never in the water
static void soak_map(unsigned seed) {
    OPXTilemap map;
    opx_tilemap_create(&map, 20, 12, 16.0f);
    srand(seed);
    for (int i = 0; i < 20 * 12; i++) {
        OPXTile* t = &map.tiles[i];
        int x = i % 20;
        if (x >= 9 && x < 14) t->flags = OPX_TILE_BLOCKED;
        else if (rand() % 4 == 0) t->height = (uint8_t)(1 + rand() % 3);
        if (t->height && rand() % 3 == 0) t->flags = OPX_TILE_LADDER;
    }
    for (int y = 4; y < 8; y++)
        for (int x = 7; x < 17; x++) opx_tilemap_at(&map, x, y)->height = 0;
    OPXBody25Config cfg = opx_body25_default_config();
    int wet = 0, inside = 0, broken = 0, climbed = 0, crossed = 0;
    for (int run = 0; run < 60; run++) {
        OPXMovingPlatform25 p[2] = {
            opx_moving_platform25_make(vec3(160, 96, 0), vec3(208, 96, 0), vec2(16, 14), 1.5f),
            opx_moving_platform25_make(vec3(60, 60, 0), vec3(60, 90, 3), vec2(14, 14), 2.0f)};
        OPXBody25 b = opx_body25_make(vec2(120, 90), 0, vec2(5, 5));
        Vec2 v = vec2(60, 0);
        bool startedWest = true;
        for (int i = 0; i < 2000; i++) {
            if (rand() % 25 == 0) v = vec2((float)(rand() % 3 - 1) * 70, (float)(rand() % 3 - 1) * 70);
            if (rand() % 50 == 0) opx_body25_jump(&b, &cfg, 1.4f);
            b.velocity = v;
            for (int k = 0; k < 2; k++) opx_moving_platform25_step(&p[k], DT);
            opx_body25_step_on(&map, &b, &cfg, p, 2, DT);

            OPXTileCoord c = opx_tilemap_world_to_tile(&map, b.position);
            const OPXTile* t = opx_tilemap_at(&map, c.x, c.y);
            if (!t || !isfinite(b.z)) { broken++; break; }
            if (b.z < (float)t->height - 0.001f) inside++;
            if ((t->flags & OPX_TILE_BLOCKED) && b.platform != &p[0]) wet++;
            if (b.climbing) climbed++;
            if (startedWest && c.x >= 14) { crossed++; startedWest = false; }
        }
    }
    CHECK(broken == 0);
    CHECK(inside == 0);
    CHECK(wet == 0);
    CHECK(climbed > 100 && crossed > 3);
    opx_tilemap_destroy(&map);
}

static void test_body25_soak(void) {
    for (unsigned seed = 1; seed <= 10; seed++) soak_map(seed);
}

int main(void) {
    test_body25_falls_and_lands();
    test_body25_jump_height();
    test_body25_walls_and_ledges();
    test_body25_step_height();
    test_body25_ladder();
    test_body25_ferry();
    test_body25_lift();
    test_body25_soak();
    test_platformer_gravity_and_floor();
    test_platformer_walls();
    test_platformer_jump();
    test_platformer_jump_timing();
    test_platformer_one_way();
    test_platformer_no_tunnelling_and_pit();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
