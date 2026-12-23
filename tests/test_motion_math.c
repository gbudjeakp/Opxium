// Unit tests for the newer maths: scalars, rectangles, shapes, transforms, random numbers, easing,
// timers, tweens, springs and shaking
#include "opxium/math.h"
#include "opxium/random.h"
#include "opxium/tween.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static bool near(float a, float b) { return fabsf(a - b) < 1e-4f; }
static bool near2(Vec2 a, Vec2 b) { return near(a.x, b.x) && near(a.y, b.y); }

static void test_scalars(void) {
    CHECK(near(opx_lerp(10, 20, 0.25f), 12.5f));
    CHECK(near(opx_inverse_lerp(10, 20, 12.5f), 0.25f));
    CHECK(near(opx_inverse_lerp(5, 5, 5), 0.0f));                    // no range: no division by zero
    CHECK(near(opx_remap(50, 0, 100, 0, 200), 100));
    CHECK(near(opx_remap_clamped(150, 0, 100, 0, 200), 200));
    CHECK(near(opx_wrap(370, 0, 360), 10) && near(opx_wrap(-10, 0, 360), 350));
    CHECK(near(opx_ping_pong(0.5f, 1), 0.5f) && near(opx_ping_pong(1.5f, 1), 0.5f) && near(opx_ping_pong(2, 1), 0));
    CHECK(near(opx_snap(37, 16), 32) && near(opx_snap(41, 16), 48));
    CHECK(opx_mod(-1, 4) == 3 && opx_mod(5, 4) == 1);
    CHECK(near(opx_approach(0, 10, 3), 3) && near(opx_approach(9, 10, 3), 10) && near(opx_approach(5, 0, 2), 3));
    CHECK(opx_sign(-3) == -1 && opx_sign(0) == 0 && opx_sign(2) == 1);
    CHECK(near(opx_smoothstep(0, 1, 0.5f), 0.5f) && opx_smoothstep(0, 1, -1) == 0 && opx_smoothstep(0, 1, 2) == 1);

    // Damping lands in the same place at any frame rate
    float a = 0, b = 0;
    for (int i = 0; i < 60; i++) a = opx_damp(a, 100, 5, 1.0f / 60);
    for (int i = 0; i < 240; i++) b = opx_damp(b, 100, 5, 1.0f / 240);
    CHECK(fabsf(a - b) < 0.01f);

    CHECK(near(opx_angle_diff(OPX_DEG2RAD(350), OPX_DEG2RAD(10)), OPX_DEG2RAD(20)));   // the short way round
    CHECK(near(opx_angle_wrap(OPX_TAU + 0.5f), 0.5f));
    CHECK(near(opx_angle_approach(0, 1, 0.25f), 0.25f));
}

static void test_vec2_more(void) {
    CHECK(near2(vec2_perp(vec2(1, 0)), vec2(0, 1)));
    CHECK(near(vec2_cross(vec2(1, 0), vec2(0, 1)), 1));
    CHECK(near2(vec2_rotate(vec2(1, 0), OPX_PI * 0.5f), vec2(0, 1)));
    CHECK(near2(vec2_rotate_around(vec2(2, 0), vec2(1, 0), OPX_PI), vec2(0, 0)));
    CHECK(near(vec2_angle(vec2(0, 1)), OPX_PI * 0.5f));
    CHECK(near2(vec2_from_angle(0), vec2(1, 0)));
    CHECK(near(vec2_angle_between(vec2(1, 0), vec2(0, 1)), OPX_PI * 0.5f));
    CHECK(near2(vec2_reflect(vec2(1, 1), vec2(0, -1)), vec2(1, -1)));
    CHECK(near2(vec2_project(vec2(3, 4), vec2(1, 0)), vec2(3, 0)));
    CHECK(near(vec2_len(vec2_clamp_len(vec2(30, 40), 5)), 5));
    CHECK(near2(vec2_clamp_len(vec2(3, 0), 5), vec2(3, 0)));
    CHECK(near2(vec2_move_towards(vec2(0, 0), vec2(10, 0), 3), vec2(3, 0)));
    CHECK(near2(vec2_move_towards(vec2(0, 0), vec2(1, 0), 3), vec2(1, 0)));   // never past
    CHECK(near2(vec2_dir(vec2(1, 1), vec2(1, 5)), vec2(0, 1)));
    CHECK(near(vec2_dist(vec2(0, 0), vec2(3, 4)), 5));
    CHECK(near2(vec2_lerp(vec2(0, 0), vec2(10, 20), 0.5f), vec2(5, 10)));
    CHECK(near2(vec2_clamp(vec2(-5, 50), vec2(0, 0), vec2(10, 10)), vec2(0, 10)));
}

static void test_rects(void) {
    OPXRect r = opx_rect(10, 20, 100, 50);
    CHECK(near2(opx_rect_center(r), vec2(60, 45)));
    CHECK(opx_rect_contains(r, vec2(10, 20)) && !opx_rect_contains(r, vec2(110, 20)));   // the far edge is outside
    CHECK(opx_rect_overlaps(r, opx_rect(100, 60, 50, 50)));
    CHECK(!opx_rect_overlaps(r, opx_rect(110, 20, 5, 5)));                               // only touching
    OPXRect i = opx_rect_intersection(r, opx_rect(100, 60, 50, 50));
    CHECK(near(i.x, 100) && near(i.y, 60) && near(i.w, 10) && near(i.h, 10));
    OPXRect u = opx_rect_union(opx_rect(0, 0, 1, 1), opx_rect(5, 5, 1, 1));
    CHECK(near(u.w, 6) && near(u.h, 6));
    CHECK(near2(opx_rect_point(r, vec2(0.5f, 1)), vec2(60, 70)));
    CHECK(near2(opx_rect_map(vec2(60, 45), r, opx_rect(0, 0, 10, 10)), vec2(5, 5)));    // the world onto a minimap
    OPXRect fit = opx_rect_fit(vec2(16, 9), opx_rect(0, 0, 100, 100));
    CHECK(near(fit.w, 100) && near(fit.h, 56.25f) && near(fit.y, 21.875f));
    OPXRect c = opx_rect_centered(vec2(5, 5), vec2(4, 2));
    CHECK(near(c.x, 3) && near(c.y, 4));
    OPXRect k = opx_rect_corners(vec2(5, 1), vec2(1, 5));
    CHECK(near(k.x, 1) && near(k.w, 4));
    CHECK(near2(opx_rect_clamp_point(r, vec2(0, 0)), vec2(10, 20)));
}

static void test_shapes(void) {
    CHECK(near2(opx_closest_on_segment(vec2(5, 5), vec2(0, 0), vec2(10, 0)), vec2(5, 0)));
    CHECK(near2(opx_closest_on_segment(vec2(-5, 5), vec2(0, 0), vec2(10, 0)), vec2(0, 0)));
    Vec2 at;
    CHECK(opx_segments_cross(vec2(0, 0), vec2(10, 10), vec2(0, 10), vec2(10, 0), &at) && near2(at, vec2(5, 5)));
    CHECK(!opx_segments_cross(vec2(0, 0), vec2(1, 0), vec2(0, 1), vec2(1, 1), NULL));
    CHECK(opx_circle_overlaps_rect(vec2(-1, 5), 2, opx_rect(0, 0, 10, 10)));
    CHECK(!opx_circle_overlaps_rect(vec2(-3, 5), 2, opx_rect(0, 0, 10, 10)));
    CHECK(opx_point_in_triangle(vec2(1, 1), vec2(0, 0), vec2(4, 0), vec2(0, 4)));
    CHECK(!opx_point_in_triangle(vec2(3, 3), vec2(0, 0), vec2(4, 0), vec2(0, 4)));
    const Vec2 ell[] = {{{0, 0}}, {{10, 0}}, {{10, 4}}, {{4, 4}}, {{4, 10}}, {{0, 10}}};   // an L: concave
    CHECK(opx_point_in_polygon(vec2(2, 8), ell, 6));
    CHECK(!opx_point_in_polygon(vec2(8, 8), ell, 6));
}

static void test_transforms(void) {
    OPXTransform2D arm = opx_transform2d(vec2(100, 100), OPX_PI * 0.5f, vec2(2, 2));
    Vec2 hand = opx_transform_point(arm, vec2(10, 0));
    CHECK(near2(hand, vec2(100, 120)));                                  // turned to point down, twice as long
    CHECK(near2(opx_transform_inverse_point(arm, hand), vec2(10, 0)));   // and back
    OPXTransform2D sword = opx_transform_combine(arm, opx_transform2d(vec2(10, 0), 0, vec2(1, 1)));
    CHECK(near2(sword.position, hand) && near(sword.rotation, OPX_PI * 0.5f));
    CHECK(near2(opx_transform_vector(arm, vec2(1, 0)), vec2(0, 2)));
}

static void test_random(void) {
    OPXRandom a = opx_random_make(42), b = opx_random_make(42), c = opx_random_make(43);
    bool same = true, differs = false;
    for (int i = 0; i < 100; i++) {
        uint32_t x = opx_random_u32(&a), y = opx_random_u32(&b), z = opx_random_u32(&c);
        same = same && x == y;
        differs = differs || x != z;
    }
    CHECK(same && differs);

    OPXRandom r = opx_random_make(7);
    int counts[4] = {0};
    bool inRange = true;
    for (int i = 0; i < 4000; i++) {
        int v = opx_random_int(&r, 3, 6);
        inRange = inRange && v >= 3 && v <= 6;
        if (v >= 3 && v <= 6) counts[v - 3]++;
        float f = opx_random_float(&r, -2, 2);
        inRange = inRange && f >= -2 && f < 2;
        Vec2 p = opx_random_in_circle(&r, vec2(5, 5), 3);
        inRange = inRange && vec2_dist(p, vec2(5, 5)) <= 3.0001f;
        inRange = inRange && near(vec2_len(opx_random_direction(&r)), 1);
    }
    CHECK(inRange);
    for (int i = 0; i < 4; i++) CHECK(counts[i] > 850 && counts[i] < 1150);   // about even
    CHECK(opx_random_int(&r, 5, 5) == 5 && opx_random_int(&r, 5, 2) == 5);

    float weights[3] = {0, 1, 0};
    CHECK(opx_random_weighted(&r, weights, 3) == 1);
    float none[2] = {0, 0};
    CHECK(opx_random_weighted(&r, none, 2) == -1);

    int deck[10] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9}, sum = 0;
    opx_random_shuffle(&r, deck, 10, sizeof(int));
    bool moved = false;
    for (int i = 0; i < 10; i++) { sum += deck[i]; moved = moved || deck[i] != i; }
    CHECK(sum == 45 && moved);

    double mean = 0;
    for (int i = 0; i < 2000; i++) mean += opx_random_normal(&r, 10, 2);
    CHECK(fabs(mean / 2000 - 10) < 0.3);

    opx_rand_seed(1);
    int first = opx_rand_int(0, 1000000);
    opx_rand_seed(1);
    CHECK(opx_rand_int(0, 1000000) == first);

    float n1 = opx_noise(3.3f, 4.4f, 9), n2 = opx_noise(3.3f, 4.4f, 9), n3 = opx_noise(3.31f, 4.4f, 9);
    CHECK(n1 == n2 && n1 >= 0 && n1 <= 1 && fabsf(n1 - n3) < 0.05f);   // the same, and smooth
    float d = opx_noise_detailed(12.5f, 3.25f, 4, 4, 16);
    CHECK(d >= 0 && d <= 1);
}

static void test_easing(void) {
    for (int e = 0; e < OPX_EASE_COUNT; e++) {
        CHECK(near(opx_ease((OPXEase)e, 0), 0));
        CHECK(near(opx_ease((OPXEase)e, 1), 1));
    }
    CHECK(near(opx_ease(OPX_EASE_LINEAR, 0.3f), 0.3f));
    CHECK(opx_ease(OPX_EASE_IN_QUAD, 0.5f) < 0.5f && opx_ease(OPX_EASE_OUT_QUAD, 0.5f) > 0.5f);
    CHECK(near(opx_ease(OPX_EASE_IN_OUT_CUBIC, 0.5f), 0.5f));
    CHECK(opx_ease(OPX_EASE_OUT_BACK, 0.7f) > 1.0f);                 // goes past the end
    CHECK(near(opx_ease(OPX_EASE_OUT_BOUNCE, 0.3f), 1 - opx_ease(OPX_EASE_IN_BOUNCE, 0.7f)));
}

static void test_timers_and_tweens(void) {
    OPXTimer once = opx_timer(1.0f, false);
    CHECK(!opx_timer_update(&once, 0.6f) && near(opx_timer_progress(&once), 0.6f));
    CHECK(opx_timer_update(&once, 0.6f) && once.done && !once.running);
    CHECK(!opx_timer_update(&once, 1.0f));                            // only once

    OPXTimer every = opx_timer(0.25f, true);
    int fired = 0;
    for (int i = 0; i < 60; i++) fired += opx_timer_update(&every, 1.0f / 60);
    CHECK(fired == 4);

    OPXTween t = opx_tween(0, 10, 1, OPX_EASE_LINEAR);
    CHECK(near(opx_tween_update(&t, 0.5f), 5) && !t.done);
    CHECK(near(opx_tween_update(&t, 2.0f), 10) && t.done);
    t.delay = 0.5f;
    opx_tween_restart(&t);
    CHECK(near(opx_tween_update(&t, 0.5f), 0));                       // still waiting
    CHECK(near(opx_tween_update(&t, 0.5f), 5));

    OPXTween pp = opx_tween(0, 1, 1, OPX_EASE_LINEAR);
    pp.mode = OPX_TWEEN_PING_PONG;
    CHECK(near(opx_tween_update(&pp, 1.5f), 0.5f) && !pp.done);
    OPXTween loop = opx_tween(0, 1, 1, OPX_EASE_LINEAR);
    loop.mode = OPX_TWEEN_LOOP;
    CHECK(near(opx_tween_update(&loop, 1.25f), 0.25f));
}

static void test_springs_and_shake(void) {
    OPXSpring s = opx_spring(0, 3, 0.3f);
    s.target = 1;
    float most = 0;
    for (int i = 0; i < 60; i++) most = fmaxf(most, opx_spring_update(&s, 1.0f / 60));
    CHECK(most > 1.0f);                                               // overshoots
    for (int i = 0; i < 600; i++) opx_spring_update(&s, 1.0f / 60);
    CHECK(fabsf(s.value - 1) < 0.001f);                               // and settles

    OPXSpring stiff = opx_spring(0, 30, 1);
    stiff.target = 1;
    opx_spring_update(&stiff, 0.25f);                                 // one long frame must not blow up
    CHECK(isfinite(stiff.value) && stiff.value < 1.5f);

    OPXSpring2 s2 = opx_spring2(vec2(0, 0), 2, 1);
    s2.target = vec2(10, -10);
    for (int i = 0; i < 300; i++) opx_spring2_update(&s2, 1.0f / 60);
    CHECK(near2(s2.value, vec2(10, -10)));

    OPXShake shake = opx_shake_make(10);
    CHECK(near2(opx_shake_update(&shake, 0.016f), vec2(0, 0)));       // still until something happens
    opx_shake_add(&shake, 2);
    CHECK(shake.trauma == 1);
    Vec2 o = opx_shake_update(&shake, 0.016f);
    CHECK(fabsf(o.x) <= 10 && fabsf(o.y) <= 10 && (o.x != 0 || o.y != 0));
    for (int i = 0; i < 120; i++) opx_shake_update(&shake, 0.016f);
    CHECK(shake.trauma == 0);
}

int main(void) {
    test_scalars();
    test_vec2_more();
    test_rects();
    test_shapes();
    test_transforms();
    test_random();
    test_easing();
    test_timers_and_tweens();
    test_springs_and_shake();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
