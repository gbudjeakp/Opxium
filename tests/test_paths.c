// Unit tests for path smoothing, jump-point search and the request queue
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

#define SIZE 40
static OPXTileCoord pathA[SIZE * SIZE], pathB[SIZE * SIZE];

static OPXTilemap random_map(int wallsIn10, int heights) {
    OPXTilemap map;
    opx_tilemap_create(&map, SIZE, SIZE, 1.0f);
    for (int i = 0; i < SIZE * SIZE; i++) {
        map.tiles[i].flags = rand() % 10 < wallsIn10 ? OPX_TILE_BLOCKED : 0;
        map.tiles[i].height = heights ? (uint8_t)(rand() % (heights + 1)) : 0;
    }
    return map;
}

static OPXTileCoord random_tile(void) { return (OPXTileCoord){rand() % SIZE, rand() % SIZE}; }

static float length_of(const OPXTileCoord* p, int n) {
    float sum = 0;
    for (int i = 1; i < n; i++) sum += hypotf((float)(p[i].x - p[i - 1].x), (float)(p[i].y - p[i - 1].y));
    return sum;
}

static bool valid_route(const OPXTilemap* map, const OPXTileCoord* p, int n, OPXTileCoord start, OPXTileCoord goal) {
    if (p[0].x != start.x || p[0].y != start.y || p[n - 1].x != goal.x || p[n - 1].y != goal.y) return false;
    for (int i = 1; i < n; i++) {
        int dx = p[i].x - p[i - 1].x, dy = p[i].y - p[i - 1].y;
        if (abs(dx) > 1 || abs(dy) > 1 || (!dx && !dy) || opx_tilemap_is_blocked(map, p[i].x, p[i].y)) return false;
        if (dx && dy && (opx_tilemap_is_blocked(map, p[i].x, p[i - 1].y) || opx_tilemap_is_blocked(map, p[i - 1].x, p[i].y)))
            return false;
    }
    return true;
}

static void test_jump_points_match_astar(void) {
    srand(1);
    int compared = 0;
    for (int m = 0; m < 60; m++) {
        OPXTilemap map = random_map(m % 5, 0);
        OPXPathOptions jps = opx_path_default_options();
        jps.jumpPoints = true;
        for (int i = 0; i < 25; i++) {
            OPXTileCoord s = random_tile(), g = random_tile();
            int a = opx_path_find(&map, s, g, NULL, pathA, SIZE * SIZE);
            int b = opx_path_find(&map, s, g, &jps, pathB, SIZE * SIZE);
            CHECK((a > 0) == (b > 0));
            if (a <= 0 || b <= 0) continue;
            compared++;
            CHECK(valid_route(&map, pathB, b, s, g));
            CHECK(fabsf(length_of(pathA, a) - length_of(pathB, b)) < 0.01f);
        }
        opx_tilemap_destroy(&map);
    }
    CHECK(compared > 500);

    // With heights it must quietly use A* and still respect the step limit
    OPXTilemap map = random_map(0, 0);
    for (int y = 0; y < SIZE; y++) opx_tilemap_at(&map, 20, y)->height = 5;
    opx_tilemap_at(&map, 20, 35)->height = 0;
    OPXPathOptions jps = opx_path_default_options();
    jps.jumpPoints = true;
    int n = opx_path_find(&map, (OPXTileCoord){5, 5}, (OPXTileCoord){35, 5}, &jps, pathA, SIZE * SIZE);
    bool throughGap = false;
    for (int i = 0; i < n; i++) throughGap |= pathA[i].x == 20 && pathA[i].y == 35;
    CHECK(n > 0 && throughGap);
    CHECK(opx_path_find(&map, (OPXTileCoord){5, 5}, (OPXTileCoord){35, 5}, &jps, pathA, 10) == -1);
    opx_tilemap_destroy(&map);
}

// Walk the box along the smoothed route in tiny steps and make sure it never overlaps a wall
static bool box_fits(const OPXTilemap* map, OPXTileCoord a, OPXTileCoord b, float r) {
    int steps = 200;
    for (int i = 0; i <= steps; i++) {
        float t = (float)i / steps;
        float x = a.x + 0.5f + (b.x - a.x) * t, y = a.y + 0.5f + (b.y - a.y) * t;
        for (int cy = (int)floorf(y - r + 0.002f); cy <= (int)floorf(y + r - 0.002f); cy++)
            for (int cx = (int)floorf(x - r + 0.002f); cx <= (int)floorf(x + r - 0.002f); cx++)
                if (opx_tilemap_is_blocked(map, cx, cy)) return false;
    }
    return true;
}

static void test_smoothing(void) {
    // Open ground: only the two ends are left, at any angle
    OPXTilemap open;
    opx_tilemap_create(&open, SIZE, SIZE, 1.0f);
    int n = opx_path_find(&open, (OPXTileCoord){2, 3}, (OPXTileCoord){30, 14}, NULL, pathA, SIZE * SIZE);
    CHECK(n > 20);
    CHECK(opx_path_smooth(&open, NULL, 0.4f, pathA, n) == 2);
    CHECK(pathA[0].x == 2 && pathA[1].x == 30 && pathA[1].y == 14);
    CHECK(opx_path_smooth(&open, NULL, 0.4f, pathA, 1) == 1 && opx_path_smooth(&open, NULL, 0.4f, pathA, 0) == 0);

    // Going round a hill must not become a walk over it
    for (int y = 0; y < 12; y++) opx_tilemap_at(&open, 10, y)->height = 1;
    OPXPathOptions flat = opx_path_default_options();
    flat.heightCost = 20.0f;
    n = opx_path_find(&open, (OPXTileCoord){5, 8}, (OPXTileCoord){15, 8}, &flat, pathA, SIZE * SIZE);
    n = opx_path_smooth(&open, &flat, 0.3f, pathA, n);
    CHECK(n > 2);
    opx_tilemap_destroy(&open);

    srand(2);
    int shorter = 0, misfit = 0;
    for (int m = 0; m < 60; m++) {
        OPXTilemap map = random_map(m % 4, 0);
        for (int i = 0; i < 25; i++) {
            OPXTileCoord s = random_tile(), g = random_tile();
            float radius = (float)(i % 6) * 0.1f;
            int count = opx_path_find(&map, s, g, NULL, pathA, SIZE * SIZE);
            if (count < 3) continue;
            float before = length_of(pathA, count);
            int kept = opx_path_smooth(&map, NULL, radius, pathA, count);
            CHECK(kept >= 2 && kept <= count);
            CHECK(pathA[0].x == s.x && pathA[0].y == s.y && pathA[kept - 1].x == g.x && pathA[kept - 1].y == g.y);
            float after = length_of(pathA, kept);
            CHECK(after <= before + 0.01f);
            if (after < before - 0.01f) shorter++;
            for (int k = 1; k < kept; k++)
                if (!box_fits(&map, pathA[k - 1], pathA[k], fminf(radius, 0.49f))) misfit++;
        }
        opx_tilemap_destroy(&map);
    }
    CHECK(shorter > 200);
    CHECK(misfit == 0);
}

static void test_queue(void) {
    static OPXPathQueue q;
    srand(3);
    OPXTilemap map = random_map(2, 1);
    opx_path_queue_init(&q, 50);

    OPXTileCoord starts[10], goals[10];
    OPXPathTicket tickets[10];
    for (int i = 0; i < 10; i++) {
        starts[i] = random_tile();
        goals[i] = random_tile();
        tickets[i] = opx_path_request(&q, &map, starts[i], goals[i], NULL);
        CHECK(tickets[i] != 0);
    }
    int count = 99;
    CHECK(opx_path_poll(&q, tickets[0], pathB, SIZE * SIZE, &count) == OPX_PATH_PENDING && count == 0);

    int updates = 0, done = 0;
    while (done < 10 && updates < 10000) {
        opx_path_queue_update(&q);
        updates++;
        for (int i = 0; i < 10; i++) {
            if (!tickets[i]) continue;
            OPXPathStatus status = opx_path_poll(&q, tickets[i], pathB, SIZE * SIZE, &count);
            if (status == OPX_PATH_PENDING) continue;
            // The same answer as asking directly
            int n = opx_path_find(&map, starts[i], goals[i], NULL, pathA, SIZE * SIZE);
            CHECK((status == OPX_PATH_FOUND) == (n > 0) && count == n);
            CHECK(n <= 0 || memcmp(pathA, pathB, (size_t)n * sizeof(OPXTileCoord)) == 0);
            CHECK(opx_path_poll(&q, tickets[i], pathB, SIZE * SIZE, &count) == OPX_PATH_INVALID);
            tickets[i] = 0;
            done++;
        }
    }
    CHECK(done == 10);
    CHECK(updates > 5);   // the work really was spread out

    // A buffer that is too small says so and keeps the route
    for (int i = 0; i < SIZE * SIZE; i++) map.tiles[i] = (OPXTile){0};
    OPXPathTicket t = opx_path_request(&q, &map, (OPXTileCoord){0, 0}, (OPXTileCoord){30, 0}, NULL);
    for (int i = 0; i < 100; i++) opx_path_queue_update(&q);
    CHECK(opx_path_poll(&q, t, pathB, 5, &count) == OPX_PATH_TOO_LONG && count == 31);
    CHECK(opx_path_poll(&q, t, pathB, 31, &count) == OPX_PATH_FOUND && count == 31);

    // Cancelling the one being worked on, and filling the queue
    t = opx_path_request(&q, &map, (OPXTileCoord){0, 0}, (OPXTileCoord){39, 39}, NULL);
    q.nodesPerUpdate = 1;
    opx_path_queue_update(&q);
    opx_path_cancel(&q, t);
    CHECK(opx_path_poll(&q, t, pathB, 5, &count) == OPX_PATH_INVALID);
    for (int i = 0; i < OPX_PATH_QUEUE_MAX; i++) CHECK(opx_path_request(&q, &map, goals[0], goals[0], NULL) != 0);
    CHECK(opx_path_request(&q, &map, goals[0], goals[0], NULL) == 0);
    opx_path_queue_update(&q);
    opx_path_queue_destroy(&q);
    opx_tilemap_destroy(&map);
}

int main(void) {
    test_jump_points_match_astar();
    test_smoothing();
    test_queue();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
