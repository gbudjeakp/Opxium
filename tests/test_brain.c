// Unit tests for senses, steering, turns, choosing, flow fields, attacks and buffered presses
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

static bool same(double a, double b) { return fabs(a - b) < 0.001; }


// 10 x 5 tiles of 10 units, with a wall down the middle that leaves the bottom row open
static OPXTilemap walled(void) {
    OPXTilemap map;
    CHECK(opx_tilemap_create(&map, 10, 5, 10));
    opx_tilemap_fill_rect(&map, 5, 0, 1, 4, opx_tile(1, OPX_TILE_BLOCKED));
    return map;
}

static void test_senses(void) {
    OPXTilemap map = walled();
    OPXSenses eyes = {.range = 60, .angle = OPX_PI / 2, .close = 8, .walls = OPX_TILE_BLOCKED};
    const Vec2 me = vec2(15, 15), right = vec2(5, 0);
    CHECK(opx_sense_sees(&eyes, &map, me, right, vec2(45, 15)));
    CHECK(!opx_sense_sees(&eyes, &map, me, right, vec2(65, 15)));     // behind the wall
    CHECK(opx_sense_sees(&eyes, NULL, me, right, vec2(65, 15)));      // no wall to ask about
    CHECK(!opx_sense_sees(&eyes, NULL, me, right, vec2(85, 15)));     // too far
    CHECK(!opx_sense_sees(&eyes, &map, me, right, vec2(5, 15)) || vec2_dist(me, vec2(5, 15)) < 8);   // behind its back
    CHECK(opx_sense_sees(&eyes, &map, me, right, vec2(8, 15)));       // but this close it notices
    CHECK(opx_sense_sees(&eyes, &map, me, vec2(0, 0), vec2(15, 45)) && !opx_sense_sees(&eyes, &map, me, right, vec2(15, 45)));

    OPXWorldSenses world = {0};
    OPXNoise heard;
    opx_sense_noise(&world, vec2(0, 0), 50, 1);
    opx_sense_noise(&world, vec2(30, 0), 30, 2);
    CHECK(opx_sense_hears(&world, vec2(25, 0), 1, 0, &heard) && heard.kind == 2 && heard.id == 2);
    CHECK(!opx_sense_hears(&world, vec2(25, 0), 1, 2, &heard));       // heard already
    CHECK(!opx_sense_hears(&world, vec2(90, 0), 1, 0, &heard) && opx_sense_hears(&world, vec2(90, 0), 3, 0, &heard));
    CHECK(!opx_sense_hears(&world, vec2(0, 0), 0, 0, &heard));
    opx_sense_update(&world, 0.6f);
    CHECK(!opx_sense_hears(&world, vec2(0, 0), 1, 0, &heard));

    OPXMemory m = {.forgetAfter = 2};
    opx_memory_update(&m, 1);
    CHECK(!m.known);
    opx_memory_see(&m, me);
    opx_memory_update(&m, 1.5f);
    CHECK(m.known && same(m.age, 1.5) && m.at.x == me.x);
    opx_memory_update(&m, 1);
    CHECK(!m.known);
    opx_tilemap_destroy(&map);
}

static void test_steering(void) {
    CHECK(same(opx_steer_seek(vec2(0, 0), vec2(9, 0)).x, 1) && vec2_len(opx_steer_seek(vec2(1, 1), vec2(1, 1))) == 0);
    CHECK(same(opx_steer_flee(vec2(5, 0), vec2(0, 0), 10).x, 0.5) && opx_steer_flee(vec2(20, 0), vec2(0, 0), 10).x == 0);
    CHECK(same(opx_steer_arrive(vec2(0, 0), vec2(5, 0), 10).x, 0.5));
    // Walking round a point ends up on the circle, and goes round it
    Vec2 at = vec2(100, 3);
    float turned = 0;
    for (int i = 0; i < 2000; i++) {
        const Vec2 before = at;
        at = vec2_add(at, vec2_scale(opx_steer_circle(at, vec2(0, 0), 40, 1), 0.5f));
        turned += vec2_angle_between(before, at);
    }
    CHECK(fabsf(vec2_len(at) - 40) < 2 && fabsf(turned) > OPX_TAU);
    const Vec2 others[3] = {vec2(0, 0), vec2(-4, 0), vec2(-4, 1)};
    CHECK(opx_steer_apart(vec2(0, 0), others, 3, 10).x > 0);

    const Vec2 way[3] = {vec2(0, 0), vec2(10, 0), vec2(10, 10)};
    int next = 0;
    CHECK(same(opx_steer_path(vec2(0, 0), way, 3, &next, 1).x, 1) && next == 1);
    CHECK(same(opx_steer_path(vec2(10, 0.5f), way, 3, &next, 1).y, 1) && next == 2);
    CHECK(vec2_len(opx_steer_path(vec2(10, 9.5f), way, 3, &next, 1)) == 0 && next == 3);

    OPXTilemap map = walled();
    CHECK(opx_steer_walls(&map, vec2(45, 15), vec2(1, 0), 10, OPX_TILE_BLOCKED).x < 0);
    CHECK(vec2_len(opx_steer_walls(&map, vec2(15, 15), vec2(1, 0), 10, OPX_TILE_BLOCKED)) == 0);
    opx_tilemap_destroy(&map);

    OPXSteer s = {0};
    opx_steer_add(&s, vec2(1, 0), 3);
    opx_steer_add(&s, vec2(-1, 0), 1);
    CHECK(same(opx_steer_result(&s).x, 1));
}

static float score(void* game, int who, int action) { (void)who; return ((const float*)game)[action]; }

static void test_turns_and_choosing(void) {
    OPXTokens t = {.most = 2};
    CHECK(opx_tokens_take(&t, 1) && opx_tokens_take(&t, 2) && !opx_tokens_take(&t, 3) && opx_tokens_take(&t, 1));
    opx_tokens_give(&t, 1);
    opx_tokens_give(&t, 9);
    CHECK(opx_tokens_take(&t, 3) && !opx_tokens_has(&t, 1) && t.count == 2);

    float scores[4] = {0.5f, 1.0f, 0.9f, -1};
    OPXRandom rng = opx_random_make(5);
    CHECK(opx_choose(score, scores, 0, 4, 0, &rng) == 1);
    int got[4] = {0};
    for (int i = 0; i < 1000; i++) got[opx_choose(score, scores, 0, 4, 0.2f, &rng)]++;
    CHECK(got[0] == 0 && got[3] == 0 && got[2] > 100 && got[1] > got[2]);
    float none[2] = {0, -3};
    CHECK(opx_choose(score, none, 0, 2, 0.5f, &rng) == -1);
}

static void test_flow(void) {
    OPXTilemap map = walled();
    OPXFlow flow = {0};
    const OPXTileCoord goal = {9, 0}, wall = {5, 0};
    CHECK(!opx_flow_build(&flow, &map, &wall, 1, NULL));
    CHECK(opx_flow_build(&flow, &map, &goal, 1, NULL));
    // Just as far as a path, from everywhere
    for (int y = 0; y < map.height; y++)
        for (int x = 0; x < map.width; x++) {
            OPXTileCoord path[64];
            const int n = opx_path_find(&map, (OPXTileCoord){x, y}, goal, NULL, path, 64);
            float length = n > 0 ? 0.0f : -1.0f;
            for (int i = 1; i < n; i++) length += path[i].x != path[i - 1].x && path[i].y != path[i - 1].y ? 1.41421356f : 1.0f;
            CHECK(same(opx_flow_distance(&flow, (OPXTileCoord){x, y}), length));
        }
    Vec2 at = vec2(3, 3);   // and following it gets there, never through the wall
    for (int i = 0; i < 400; i++) {
        at = vec2_add(at, vec2_scale(opx_flow_direction(&flow, &map, at), 0.5f));
        const OPXTileCoord c = opx_tilemap_world_to_tile(&map, at);
        CHECK(!opx_tilemap_is_blocked(&map, c.x, c.y));
    }
    const OPXTileCoord end = opx_tilemap_world_to_tile(&map, at);
    CHECK(end.x == 9 && end.y == 0);
    opx_tilemap_set(&map, 5, 4, opx_tile(1, OPX_TILE_BLOCKED));   // closed: no way any more
    CHECK(opx_flow_build(&flow, &map, &goal, 1, NULL) && opx_flow_distance(&flow, (OPXTileCoord){0, 0}) == -1);
    CHECK(vec2_len(opx_flow_direction(&flow, &map, vec2(3, 3))) == 0 && opx_flow_distance(&flow, (OPXTileCoord){-1, 0}) == -1);
    opx_flow_free(&flow);
    opx_tilemap_destroy(&map);
}

static void test_attack(void) {
    static const OPXAttackTimes SLASH = {0.2f, 0.1f, 0.3f};
    OPXAttack a = {0};
    CHECK(!opx_attack_busy(&a) && !opx_attack_touch(&a, 1));
    opx_attack_start(&a, &SLASH);
    CHECK(a.phase == OPX_ATTACK_WINDUP && !opx_attack_touch(&a, 1));
    opx_attack_update(&a, 5);                 // a long frame: the blow still comes
    CHECK(a.phase == OPX_ATTACK_ACTIVE && a.entered && opx_attack_touch(&a, 1) && !opx_attack_touch(&a, 1) && opx_attack_touch(&a, 2));
    opx_attack_update(&a, 0.01f);
    CHECK(a.phase == OPX_ATTACK_RECOVERY && !opx_attack_touch(&a, 3));
    opx_attack_update(&a, 5);
    CHECK(!opx_attack_busy(&a));
    opx_attack_start(&a, &(OPXAttackTimes){.active = 0.1f});
    CHECK(a.phase == OPX_ATTACK_ACTIVE && opx_attack_touch(&a, 1));
    opx_attack_update(&a, 0.1f);
    CHECK(!opx_attack_busy(&a));
}

static void test_buffer(void) {
    static OPXInput input;
    static OPXRawInput raw;
    opx_input_init(&input, NULL);
    CHECK(opx_input_parse_map(&input, "{\"actions\":{\"hit\":[\"J\"]}}"));
    opx_input_update_from(&input, &raw);
    CHECK(!opx_action_buffered(&input, "hit", 1));      // nothing was ever pressed
    raw.time = 10;
    raw.keys[GLFW_KEY_J] = true;
    opx_input_update_from(&input, &raw);
    raw.time = 10.1;
    raw.keys[GLFW_KEY_J] = false;
    opx_input_update_from(&input, &raw);
    CHECK(opx_action_buffered(&input, "hit", 0.15f) && !opx_action_buffered(&input, "hit", 0.05f));
    opx_action_use(&input, "hit");
    CHECK(!opx_action_buffered(&input, "hit", 0.15f));
}

int main(void) {
    test_senses();
    test_steering();
    test_turns_and_choosing();
    test_flow();
    test_attack();
    test_buffer();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
