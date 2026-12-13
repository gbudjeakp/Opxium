// Unit tests for slopes, ladders and moving platforms (platformer.h) and 2D shapes (shape2d.h)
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
#define TS 16.0f

// '#' solid, '=' one-way, '/' and '\' slopes, 'aA' and 'Bb' gentle slopes up and down, 'H' ladder
static OPXTilemap map_from(const char* const* rows, int h) {
    OPXTilemap map;
    opx_tilemap_create(&map, (int)strlen(rows[0]), h, TS);
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < map.width; x++) {
            char c = rows[y][x];
            bool gentle = strchr("aABb", c) != NULL;
            static const uint8_t halves[4] = {OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_LOW, OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_HIGH,
                                              OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_HIGH, OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_LOW};
            opx_tilemap_at(&map, x, y)->flags = gentle ? halves[c == 'a' ? 0 : c == 'A' ? 1 : c == 'B' ? 2 : 3] : c == '#' ? OPX_TILE_BLOCKED : c == '=' ? OPX_TILE_ONEWAY
                : c == '/' ? OPX_TILE_SLOPE_UP : c == '\\' ? OPX_TILE_SLOPE_DOWN : c == 'H' ? OPX_TILE_LADDER : 0;
        }
    }
    return map;
}

static float bottom(const OPXPlatformBody* b) { return b->position.y + b->halfExtents.y; }

static const char* const HILL[] = {
    "..................",
    "..................",
    "..................",
    ".......##.........",
    "....../##\\........",
    "...../####\\.......",
    "..../######\\......",
    "##################",
};

// The ground height of HILL at x
static float hill_surface(float x) {
    float t = x / TS, up = 0;
    if (t >= 4 && t < 7) up = t - 4;
    else if (t >= 7 && t < 9) up = 4;
    else if (t >= 9 && t < 12) up = 12 - t;
    return (7 - up) * TS;
}

// A gentle hill as long as HILL, half as steep, with a steep way down at its end
static const char* const GENTLE[] = {
    "..................",
    "..................",
    "..................",
    "..................",
    "..................",
    "......aA#Bb.......",
    "....aA#####\\......",
    "##################",
};

static float gentle_surface(float x) {
    float t = x / TS, up = 0;
    if (t >= 4 && t < 8) up = (t - 4) / 2;
    else if (t >= 8 && t < 9) up = 2;
    else if (t >= 9 && t < 11) up = 2 - (t - 9) / 2;
    else if (t >= 11 && t < 12) up = 12 - t;
    return (7 - up) * TS;
}

static void walk_over(const char* const* rows, float (*surface)(float), float highest) {
    OPXTilemap map = map_from(rows, 8);
    OPXPlatformConfig cfg = opx_platformer_default_config(TS);

    const float speeds[3] = {40, 128, 400}, widths[3] = {3, 5, 7};
    for (int dir = -1; dir <= 1; dir += 2) {
        for (int s = 0; s < 3; s++) {
            for (int w = 0; w < 3; w++) {
                OPXPlatformBody b = opx_platformer_make(vec2(dir > 0 ? 24 : 250, 7 * TS - 8), vec2(widths[w], 8));
                for (int i = 0; i < 10; i++) opx_platformer_step(&map, &b, &cfg, DT);
                CHECK(b.grounded);
                int air = 0, off = 0, landed = 0, walls = 0;
                for (int i = 0; i < 2000 && (dir > 0 ? b.position.x < 250 : b.position.x > 24); i++) {
                    b.velocity.x = dir * speeds[s];
                    opx_platformer_step(&map, &b, &cfg, DT);
                    float want = fmaxf(surface(b.position.x), highest);
                    if (!b.grounded) air++;
                    if (b.justLanded) landed++;
                    if (b.hitWallLeft || b.hitWallRight) walls++;
                    if (!near(bottom(&b), want, 0.6f)) off++;
                }
                CHECK(dir > 0 ? b.position.x >= 250 : b.position.x <= 24);   // made it across
                CHECK(air == 0);
                CHECK(landed == 0);
                CHECK(walls == 0);
                CHECK(off == 0);
            }
        }
    }
    opx_tilemap_destroy(&map);
}

static void test_walk_over_hill(void) {
    // Without the blocks on top: up three tiles, across and down again
    const char* rows[8];
    memcpy(rows, HILL, sizeof(rows));
    rows[3] = "..................";
    walk_over(rows, hill_surface, 4 * TS);
    walk_over(GENTLE, gentle_surface, 0);
}

static void test_gentle_slopes(void) {
    OPXPlatformConfig cfg = opx_platformer_default_config(TS);
    float left, right;
    CHECK(!opx_tile_slope(OPX_TILE_BLOCKED | OPX_TILE_SLOPE_LOW, &left, &right));
    CHECK(opx_tile_slope(OPX_TILE_SLOPE_UP, &left, &right) && left == 0.0f && right == 1.0f);
    CHECK(opx_tile_slope(OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_HIGH, &left, &right) && left == 1.0f && right == 0.5f);

    // A high half without its low half is a step: a wall at half a tile from its low side...
    const char* const step[] = {"........", "........", "........", "....A##.", "########"};
    OPXTilemap map = map_from(step, 5);
    OPXPlatformBody b = opx_platformer_make(vec2(2 * TS, 3.5f * TS), vec2(5, 8));
    for (int i = 0; i < 60; i++) { b.velocity.x = 100; opx_platformer_step(&map, &b, &cfg, DT); }
    CHECK(b.hitWallRight && near(b.position.x, 4 * TS - 5, 0.01f) && near(bottom(&b), 4 * TS, 0.01f));
    // ...which can be jumped over, after which it carries on up
    opx_platformer_press_jump(&b, &cfg);
    for (int i = 0; i < 40; i++) { b.velocity.x = 60; opx_platformer_step(&map, &b, &cfg, DT); }
    CHECK(b.grounded && b.position.x > 5 * TS && near(bottom(&b), 3 * TS, 0.01f));
    opx_tilemap_destroy(&map);

    // A low half with a wall behind it: the wall still stands
    const char* const wall[] = {"........", "........", "........", "....a##.", "########"};
    map = map_from(wall, 5);
    b = opx_platformer_make(vec2(2 * TS, 3.5f * TS), vec2(5, 8));
    for (int i = 0; i < 60; i++) { b.velocity.x = 100; opx_platformer_step(&map, &b, &cfg, DT); }
    CHECK(b.hitWallRight && b.onSlope && near(b.position.x, 5 * TS - 5, 0.01f));
    opx_tilemap_destroy(&map);
}

static void test_slope_under_ceiling(void) {
    // The way up is only a tile high at the top: a tall body stops on the slope, a small one passes
    const char* const rows[] = {"..........", "..........", "....######", "..........", "..../#####", ".../######", "##########"};
    OPXTilemap map = map_from(rows, 7);
    OPXPlatformConfig cfg = opx_platformer_default_config(TS);
    for (int tall = 0; tall < 2; tall++) {
        OPXPlatformBody b = opx_platformer_make(vec2(24, 80), vec2(5, tall ? 10 : 7));
        int stuck = 0;
        for (int i = 0; i < 300; i++) {
            b.velocity.x = 70;
            opx_platformer_step(&map, &b, &cfg, DT);
            if (b.position.x > 4 * TS && b.position.y - b.halfExtents.y < 3 * TS - 0.01f) stuck++;
        }
        CHECK(stuck == 0 && b.hitWallRight);
        CHECK(tall ? b.position.x < 5 * TS : b.position.x > 9 * TS);
    }
    opx_tilemap_destroy(&map);
}

static void test_slope_details(void) {
    OPXTilemap map = map_from(HILL, 8);
    OPXPlatformConfig cfg = opx_platformer_default_config(TS);

    // Falling onto the middle of a slope
    OPXPlatformBody b = opx_platformer_make(vec2(5.5f * TS, 20), vec2(5, 8));
    for (int i = 0; i < 120; i++) opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.grounded && b.onSlope && near(bottom(&b), 5.5f * TS, 0.01f));
    CHECK(near(b.position.x, 5.5f * TS, 0.01f));   // does not slide down

    // Jumping off a slope works, and at full height
    float start = bottom(&b), peak = start;
    opx_platformer_press_jump(&b, &cfg);
    for (int i = 0; i < 90; i++) {
        opx_platformer_step(&map, &b, &cfg, DT);
        peak = fminf(peak, bottom(&b));
    }
    CHECK(near(start - peak, cfg.jumpHeight, 4) && b.grounded && b.onSlope);

    // The wall at the top of this hill (one tile higher than the slope) still stops the body
    for (int i = 0; i < 200; i++) { b.velocity.x = 80; opx_platformer_step(&map, &b, &cfg, DT); }
    CHECK(b.hitWallRight && near(b.position.x, 7 * TS - 5, 0.01f));
    opx_tilemap_destroy(&map);

    // A free-standing slope is a wall from its high side and a ceiling from below
    const char* const ramp[] = {"........", "........", "..../...", "........", "........", "########"};
    map = map_from(ramp, 6);
    b = opx_platformer_make(vec2(6 * TS, 2.6f * TS), vec2(4, 4));
    b.velocity.x = -200;
    float y = b.position.y;
    OPXPlatformConfig floating = cfg;
    floating.gravity = 0;
    for (int i = 0; i < 20; i++) { b.velocity.x = -200; opx_platformer_step(&map, &b, &floating, DT); }
    CHECK(b.hitWallLeft && near(b.position.x, 5 * TS + 4, 0.01f) && b.position.y == y);
    b = opx_platformer_make(vec2(4.5f * TS, 4 * TS), vec2(4, 4));
    b.velocity.y = -200;
    for (int i = 0; i < 5; i++) opx_platformer_step(&map, &b, &floating, DT);
    CHECK(near(b.position.y, 3 * TS + 4, 0.01f));
    opx_tilemap_destroy(&map);
}

static void test_ladders(void) {
    const char* const rows[] = {
        "..........",
        "..........",
        "..##H###..",
        "....H.....",
        "....H.....",
        "....H.....",
        "##########",
    };
    OPXTilemap map = map_from(rows, 7);
    OPXPlatformConfig cfg = opx_platformer_default_config(TS);
    OPXPlatformBody b = opx_platformer_make(vec2(4.5f * TS, 6 * TS - 8), vec2(5, 8));
    for (int i = 0; i < 5; i++) opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.grounded && !b.climbing);

    // Pressing down at the foot does nothing
    b.climb = 1;
    opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.grounded && !b.climbing);

    // Up, let go half way: the body hangs there
    b.climb = -1;
    for (int i = 0; i < 20; i++) opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.climbing && !b.grounded && near(b.position.y, 6 * TS - 8 - 20 * DT * cfg.climbSpeed, 0.1f));
    float y = b.position.y;
    b.climb = 0;
    for (int i = 0; i < 60; i++) opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.climbing && b.position.y == y);

    // On to the top, keeping the key held: stands there without bouncing
    b.climb = -1;
    for (int i = 0; i < 120; i++) opx_platformer_step(&map, &b, &cfg, DT);
    int hops = 0;
    for (int i = 0; i < 60; i++) {
        opx_platformer_step(&map, &b, &cfg, DT);
        if (!b.grounded || b.climbing) hops++;
    }
    CHECK(hops == 0 && near(bottom(&b), 2 * TS, 0.01f));

    // Stands on the ladder top like on the floor beside it, and can walk off and back
    b.climb = 0;
    for (int i = 0; i < 20; i++) { b.velocity.x = 60; opx_platformer_step(&map, &b, &cfg, DT); CHECK(b.grounded); }
    for (int i = 0; i < 20; i++) { b.velocity.x = -60; opx_platformer_step(&map, &b, &cfg, DT); CHECK(b.grounded); }
    b.velocity.x = 0;

    // Down again, all the way to the floor
    b.climb = 1;
    opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.climbing);
    for (int i = 0; i < 120; i++) opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.grounded && !b.climbing && near(bottom(&b), 6 * TS, 0.01f));

    // Jump off half way up, even while still holding up; it can be caught again later
    b.climb = -1;
    for (int i = 0; i < 20; i++) opx_platformer_step(&map, &b, &cfg, DT);
    opx_platformer_press_jump(&b, &cfg);
    opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(b.justJumped && !b.climbing && b.velocity.y < 0);
    opx_platformer_step(&map, &b, &cfg, DT);
    CHECK(!b.climbing);

    // Without touching climb, walking past a ladder changes nothing
    b = opx_platformer_make(vec2(2 * TS, 6 * TS - 8), vec2(5, 8));
    for (int i = 0; i < 80; i++) { b.velocity.x = 100; opx_platformer_step(&map, &b, &cfg, DT); CHECK(!b.climbing); }
    CHECK(b.position.x > 7 * TS);
    opx_tilemap_destroy(&map);
}

static void test_moving_platforms(void) {
    const char* const rows[] = {
        "....................", "....................", "....................", "....................",
        "....................", "....................", "....................", "....................",
        "####............####",
    };
    OPXTilemap map = map_from(rows, 9);
    OPXPlatformConfig cfg = opx_platformer_default_config(TS);

    // The platform itself: out, rest, back, rest
    OPXMovingPlatform p = opx_moving_platform_make(vec2(50, 50), vec2(80, 90), vec2(20, 3), 100);
    for (int i = 0; i < 30; i++) opx_moving_platform_step(&p, DT);   // 50 units long, half a second
    CHECK(near(p.position.x, 80, 0.01f) && near(p.position.y, 90, 0.01f));
    opx_moving_platform_step(&p, DT);
    CHECK(p.moved.x == 0 && p.moved.y == 0);
    for (int i = 0; i < 60; i++) opx_moving_platform_step(&p, DT);
    CHECK(near(p.position.x, 50, 0.01f));
    OPXMovingPlatform still = opx_moving_platform_make(vec2(5, 5), vec2(5, 5), vec2(2, 2), 10);
    opx_moving_platform_step(&still, DT);
    CHECK(still.position.x == 5 && still.moved.x == 0);   // no division by zero

    // Riding: sideways, up and down, at several speeds
    const Vec2 ways[4] = {vec2(120, 0), vec2(0, -50), vec2(0, 60), vec2(90, -50)};   // stays under the map's top wall
    for (int w = 0; w < 4; w++) {
        for (float speed = 30; speed <= 240; speed *= 2) {
            Vec2 from = vec2(80, 72);
            OPXMovingPlatform lift = opx_moving_platform_make(from, vec2_add(from, ways[w]), vec2(20, 3), speed);
            OPXPlatformBody b = opx_platformer_make(vec2(84, 72 - 3 - 8 - 10), vec2(5, 8));
            for (int i = 0; i < 30; i++) opx_platformer_step_on(&map, &b, &cfg, &lift, 1, DT);
            CHECK(b.grounded && b.platform == &lift);
            int lost = 0;
            for (int i = 0; i < 600; i++) {
                opx_moving_platform_step(&lift, DT);
                opx_platformer_step_on(&map, &b, &cfg, &lift, 1, DT);
                if (!b.grounded || b.justLanded || !near(bottom(&b), lift.position.y - 3, 0.02f) ||
                    !near(b.position.x - lift.position.x, 4, 0.05f)) lost++;
            }
            CHECK(lost == 0);
        }
    }

    // Jumping up through one from below, dropping back down, and walking off the end
    OPXMovingPlatform lift = opx_moving_platform_make(vec2(32, 96), vec2(32, 96), vec2(20, 3), 0);
    OPXPlatformBody b = opx_platformer_make(vec2(32, 120), vec2(5, 8));
    for (int i = 0; i < 10; i++) opx_platformer_step_on(&map, &b, &cfg, &lift, 1, DT);
    CHECK(b.grounded && !b.platform);
    opx_platformer_press_jump(&b, &cfg);
    for (int i = 0; i < 90; i++) opx_platformer_step_on(&map, &b, &cfg, &lift, 1, DT);
    CHECK(b.grounded && b.platform == &lift && near(bottom(&b), 93, 0.01f));
    opx_platformer_drop_down(&b);
    for (int i = 0; i < 60; i++) opx_platformer_step_on(&map, &b, &cfg, &lift, 1, DT);
    CHECK(b.grounded && !b.platform && near(bottom(&b), 128, 0.01f));

    // A wall scrapes the rider off instead of letting it through
    for (int y = 0; y < 9; y++) opx_tilemap_at(&map, 10, y)->flags = OPX_TILE_BLOCKED;
    lift = opx_moving_platform_make(vec2(90, 72), vec2(300, 72), vec2(20, 3), 100);
    b = opx_platformer_make(vec2(90, 61), vec2(5, 8));
    for (int i = 0; i < 60; i++) {
        opx_moving_platform_step(&lift, DT);
        opx_platformer_step_on(&map, &b, &cfg, &lift, 1, DT);
        CHECK(b.position.x <= 160 - 5 + 0.01f);
    }
    opx_tilemap_destroy(&map);
}

// Two ways a body once ended up inside the ground or on the wrong side of it
static void test_slope_edges(void) {
    // Still rising from a jump, but slower than the slope: the ground after the slope must carry it
    const char* const peak[] = {"........", "........", "../\\....", "./##\\...", "########"};
    OPXTilemap map = map_from(peak, 5);
    OPXPlatformConfig cfg = opx_platformer_default_config(TS);
    for (int side = -1; side <= 1; side += 2) {
        float middle = 3 * TS;
        OPXPlatformBody b = opx_platformer_make(vec2(middle + side * (TS + 1), 3 * TS + 1 - 8), vec2(5, 8));
        b.velocity = vec2(-side * 130.0f, -40);
        opx_platformer_step(&map, &b, &cfg, DT);
        CHECK(fabsf(b.position.x - middle) < TS && !b.hitWallLeft && !b.hitWallRight);
        CHECK(bottom(&b) <= 2 * TS + fabsf(b.position.x - middle) + 0.01f);
    }
    opx_tilemap_destroy(&map);

    // The same where the slope ends at flat ground
    const char* const hill[] = {"........", "........", "........", "./###\\..", "########"};
    map = map_from(hill, 5);
    for (int side = -1; side <= 1; side += 2) {
        float middle = 3.5f * TS;
        OPXPlatformBody b = opx_platformer_make(vec2(middle + side * (1.5f * TS + 1), 3 * TS + 1 - 8), vec2(5, 8));
        b.velocity = vec2(-side * 130.0f, -10);
        opx_platformer_step(&map, &b, &cfg, DT);
        CHECK(fabsf(b.position.x - middle) < 1.5f * TS && bottom(&b) <= 3 * TS + 0.01f);
    }
    opx_tilemap_destroy(&map);

    // Wedged between a slope and a low ceiling, with the head a rounding error into the ceiling
    const char* const low[] = {"........", "########", "........", "..aA####", "########"};
    map = map_from(low, 5);
    OPXPlatformBody b = opx_platformer_make(vec2(3.5f * TS, 2 * TS + 10 - 0.0005f), vec2(5, 10));
    for (int i = 0; i < 30; i++) {
        float before = b.position.x;
        b.velocity.x = i < 15 ? -130 : 130;
        opx_platformer_step(&map, &b, &cfg, DT);
        CHECK(fabsf(b.position.x - before) < 130 * DT + 0.01f);
    }
    opx_tilemap_destroy(&map);
}

// The same numbers on every platform, which rand() does not promise
static uint32_t soakState;
static int soak_rand(void) {
    soakState = soakState * 1664525u + 1013904223u;
    return (int)(soakState >> 16);
}

// Throw bodies around a level full of everything: they must never end up inside a wall or fly off
static void test_soak(void) {
    const char* const rows[] = {
        "............................", "............................", "......====....../##\\........",
        "..H............/####\\.......", "..H####......./######\\...H..", "..H........##########...#H##",
        "..H../\\........aABb......H..", "..H./##\\...aA######Bb....H..", "############################",
    };
    OPXTilemap map = map_from(rows, 9);
    OPXPlatformConfig cfg = opx_platformer_default_config(TS);
    soakState = 9;
    int inside = 0, outside = 0;
    for (int run = 0; run < 600; run++) {
        OPXMovingPlatform lift = opx_moving_platform_make(vec2(150, 110), vec2(300, 40), vec2(16, 3), 90);
        OPXPlatformBody b = opx_platformer_make(vec2(40 + soak_rand() % 360, 10), vec2(3 + soak_rand() % 5, 4 + soak_rand() % 8));
        float vx = 0;
        for (int i = 0; i < 1200; i++) {
            if (soak_rand() % 20 == 0) vx = (float)(soak_rand() % 3 - 1) * 130;
            if (soak_rand() % 25 == 0) b.climb = (float)(soak_rand() % 3 - 1);
            if (soak_rand() % 30 == 0) opx_platformer_press_jump(&b, &cfg);
            if (soak_rand() % 60 == 0) opx_platformer_drop_down(&b);
            b.velocity.x = vx;
            opx_moving_platform_step(&lift, DT);
            opx_platformer_step_on(&map, &b, &cfg, &lift, 1, DT);
            // The middle of the body may never be in solid ground
            if (opx_tilemap_is_blocked(&map, (int)floorf(b.position.x / TS), (int)floorf((bottom(&b) - 0.01f) / TS)) &&
                b.position.y > 0) inside++;
            if (b.position.x < 0 || b.position.x > 28 * TS || bottom(&b) > 8 * TS + 0.01f) outside++;
        }
    }
    CHECK(inside == 0);
    CHECK(outside == 0);
    opx_tilemap_destroy(&map);
}

static void test_shapes(void) {
    OPXShape2D box = opx_shape_box(vec2(10, 5)), ball = opx_shape_circle(4);
    OPXContact2D c;

    CHECK(opx_shapes_contact(box, vec2(18, 0), box, vec2(0, 0), &c) && c.normal.x == 1 && near(c.depth, 2, 0.001f));
    CHECK(opx_shapes_contact(box, vec2(0, -9), box, vec2(0, 0), &c) && c.normal.y == -1 && near(c.depth, 1, 0.001f));
    CHECK(!opx_shapes_touch(box, vec2(20, 0), box, vec2(0, 0)));        // edges only
    CHECK(opx_shapes_contact(ball, vec2(6, 0), ball, vec2(0, 0), &c) && c.normal.x == 1 && near(c.depth, 2, 0.001f));
    CHECK(opx_shapes_contact(ball, vec2(3, 3), ball, vec2(3, 3), &c) && near(c.depth, 8, 0.001f));
    CHECK(opx_shapes_touch(ball, vec2(13, 0), box, vec2(0, 0)));
    CHECK(!opx_shapes_touch(ball, vec2(13, 8), box, vec2(0, 0)));       // past the corner, though the bounds overlap

    // Moving a out by the contact always separates any two shapes
    srand(4);
    for (int i = 0; i < 5000; i++) {
        OPXShape2D a = rand() & 1 ? opx_shape_box(vec2(1 + rand() % 9, 1 + rand() % 9)) : opx_shape_circle(1 + rand() % 9);
        OPXShape2D b = rand() & 1 ? opx_shape_box(vec2(1 + rand() % 9, 1 + rand() % 9)) : opx_shape_circle(1 + rand() % 9);
        Vec2 pa = vec2((float)(rand() % 200) / 10, (float)(rand() % 200) / 10), pb = vec2(10, 10);
        CHECK(opx_shapes_touch(a, pa, b, pb) == opx_shapes_touch(b, pb, a, pa));
        if (!opx_shapes_contact(a, pa, b, pb, &c)) continue;
        CHECK(c.depth > 0 && near(vec2_len(c.normal), 1, 0.001f));
        CHECK(!opx_shapes_touch(a, vec2_add(pa, vec2_scale(c.normal, c.depth + 0.001f)), b, pb));
    }

    float t;
    CHECK(opx_shape_raycast(box, vec2(50, 0), vec2(0, 0), vec2(100, 0), &t) && near(t, 0.4f, 0.001f));
    CHECK(opx_shape_raycast(ball, vec2(50, 0), vec2(0, 0), vec2(100, 0), &t) && near(t, 0.46f, 0.001f));
    CHECK(opx_shape_raycast(ball, vec2(1, 0), vec2(0, 0), vec2(100, 0), &t) && t == 0);
    CHECK(!opx_shape_raycast(ball, vec2(50, 5), vec2(0, 0), vec2(100, 0), &t));
    CHECK(!opx_shape_raycast(box, vec2(50, 0), vec2(0, 0), vec2(30, 0), &t));
    CHECK(!opx_shape_raycast(box, vec2(-50, 0), vec2(0, 0), vec2(100, 0), &t));   // behind
    CHECK(!opx_shape_raycast(ball, vec2(50, 0), vec2(0, 0), vec2(0, 0), &t));
    CHECK(opx_shape_contains(box, vec2(0, 0), vec2(9, 4)) && !opx_shape_contains(ball, vec2(0, 0), vec2(3, 3)));
}

int main(void) {
    test_walk_over_hill();
    test_gentle_slopes();
    test_slope_under_ceiling();
    test_slope_details();
    test_ladders();
    test_moving_platforms();
    test_slope_edges();
    test_soak();
    test_shapes();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
