// Unit tests for effects that run out, the calendar, and the shapes of trails and lightning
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


static int ticks, ends;
static void tick(OPXStats* s, const OPXEffect* e, void* user) {
    (void)user;
    ticks++;
    opx_stat_change(s, "hp", -1);
    if (strcmp(e->source, "curse") == 0)      // adding and ending while they run
        for (int i = 0; i < 20; i++) opx_effect_add(s, &(OPXEffect){.source = "swarm", .stacking = OPX_STACK_ADD, .seconds = 1});
}
static void end(OPXStats* s, const OPXEffect* e, void* user) { (void)s; (void)e; (void)user; ends++; }
static void put_back(OPXEffect* e, void* data) { (void)data; if (strcmp(e->source, "poison") == 0) { e->onTick = tick; e->onEnd = end; } }

static OPXStats hero(void) {
    OPXStats s = {0};
    opx_stat_set(&s, "max_hp", 20);
    opx_stat_set(&s, "hp", 20);
    opx_stat_limit_by(&s, "hp", 0, "max_hp");
    return s;
}

static void test_effects(void) {
    OPXStats s = hero();
    opx_effect_add(&s, &(OPXEffect){.source = "storm", .stat = "max_hp", .percent = -50, .seconds = 10, .fades = true});
    CHECK(same(opx_stat(&s, "max_hp"), 10) && same(opx_stat(&s, "hp"), 10));
    opx_effects_update(&s, 0, 5);
    CHECK(same(opx_stat(&s, "max_hp"), 15) && same(opx_stat(&s, "hp"), 10));   // the life itself does not come back
    CHECK(same(opx_effect_left(&s, "storm"), 5) && opx_effect_left(&s, "rain") == 0);
    opx_effects_update(&s, 0, 6);
    CHECK(same(opx_stat(&s, "max_hp"), 20) && opx_effect_count(&s, NULL) == 0 && same(opx_stat(&s, "hp"), 10));

    OPXEffect haste = {.source = "haste", .stat = "speed", .add = 2, .seconds = 4};
    opx_effect_add(&s, &haste);
    opx_effects_update(&s, 0, 3);
    opx_effect_add(&s, &haste);                                          // refresh
    CHECK(opx_effect_count(&s, "haste") == 1 && same(opx_effect_left(&s, "haste"), 4) && same(opx_stat(&s, "speed"), 2));
    haste.stacking = OPX_STACK_EXTEND;
    opx_effect_add(&s, &haste);
    CHECK(same(opx_effect_left(&s, "haste"), 8) && same(opx_stat(&s, "speed"), 2));
    haste.stacking = OPX_STACK_KEEP;
    opx_effect_add(&s, &haste);
    CHECK(same(opx_effect_left(&s, "haste"), 8));
    haste.stacking = OPX_STACK_ADD;
    haste.most = 2;
    opx_effect_add(&s, &haste);
    opx_effect_add(&s, &haste);
    CHECK(opx_effect_count(&s, "haste") == 2 && same(opx_stat(&s, "speed"), 4));
    opx_effects_update(&s, 1, 100);                                      // another clock
    CHECK(opx_effect_count(&s, "haste") == 2 && opx_effect_end(&s, "haste") == 2 && opx_stat(&s, "speed") == 0);

    ticks = ends = 0;
    opx_effect_add(&s, &(OPXEffect){.source = "poison", .seconds = 3, .tick = 1, .onTick = tick, .onEnd = end});
    opx_effects_update(&s, 0, 0.5);
    CHECK(ticks == 0);
    OPXSave* save = opx_save_new();
    opx_effects_save(&s, save, "hero.");
    OPXStats loaded = hero();
    opx_effects_load(&loaded, save, "hero.", put_back, NULL);
    CHECK(same(opx_effect_left(&loaded, "poison"), 2.5));
    opx_save_free(save);
    opx_effects_update(&loaded, 0, 0.5);
    CHECK(ticks == 1 && same(opx_stat(&loaded, "hp"), 19));
    opx_stats_free(&loaded);
    opx_effects_update(&s, 0, 60);                                       // all of its ticks and no more
    CHECK(ticks == 4 && ends == 1 && same(opx_stat(&s, "hp"), 7));

    opx_effect_add(&s, &(OPXEffect){.source = "curse", .tick = 1, .onTick = tick, .onEnd = end});   // until it is ended
    CHECK(isinf(opx_effect_left(&s, "curse")));
    opx_effects_update(&s, 0, 1);
    CHECK(opx_effect_count(&s, "swarm") == 20 && opx_effect_end(&s, "curse") == 1 && ends == 2);
    opx_stats_free(&s);
}

static int order[16], calls;
static void note(OPXClock* c, double when, void* data) { CHECK(c->time == when); if (calls < 16) order[calls++] = *(int*)data; }
static void once_more(OPXClock* c, double when, void* data) { calls++; if (when < 5) opx_clock_at(c, when + 1, once_more, data); }

static void test_clock(void) {
    OPXClock c = opx_clock_make(24, 30, 12);
    static const char* const SEASONS[4] = {"spring", "summer", "autumn", "winter"};
    c.seasons = SEASONS;
    c.seasonCount = 4;
    OPXDate d = opx_clock_date(&c);
    CHECK(d.year == 1 && d.month == 1 && d.day == 1 && d.hour == 0 && d.season == 0);
    for (int hour = 0; hour < 24; hour++) {                              // no hour is off by a hair
        c.time = opx_clock_when(&c, 2, 7, 30, hour);
        d = opx_clock_date(&c);
        CHECK(d.year == 2 && d.month == 7 && d.day == 30 && d.hour == hour && d.minute == 0);
    }
    CHECK(strcmp(opx_clock_season(&c), "autumn") == 0);

    c.time = 0;
    int day = 1, half = 2, letter = 3;
    opx_clock_every(&c, 1, note, &day);
    const int halves = opx_clock_every(&c, 0.5, note, &half);
    CHECK(opx_clock_at(&c, 1.25, note, &letter) && !opx_clock_at(&c, 0, note, &letter));
    opx_clock_skip(&c, 2);
    const int want[7] = {2, 1, 2, 3, 2, 1, 2};
    CHECK(calls == 7 && memcmp(order, want, sizeof(want)) == 0 && same(c.time, 2));
    opx_clock_cancel(&c, halves);
    calls = 0;
    c.daysPerSecond = 0.5;
    opx_clock_update(&c, 1.9f);
    CHECK(calls == 0);
    c.paused = true;
    opx_clock_update(&c, 10);
    CHECK(calls == 0);
    c.paused = false;
    opx_clock_update(&c, 0.2f);
    CHECK(calls == 1);
    opx_clock_free(&c);

    c.time = 0;
    calls = 0;
    opx_clock_at(&c, 1, once_more, NULL);                                // each asks for the next
    opx_clock_skip(&c, 100);
    CHECK(calls == 5 && c.dueCount == 0);
    opx_clock_free(&c);

    CHECK(opx_real_away(opx_real_time() + 1000, 50) == 0 && opx_real_away(opx_real_time() - 1000, 50) == 50);
}

static void test_shapes(void) {
    Vec2 a[33], b[33];
    opx_bolt_points(vec2(0, 0), vec2(100, 0), 0.2f, 7, a, 33);
    opx_bolt_points(vec2(0, 0), vec2(100, 0), 0.2f, 7, b, 33);
    CHECK(memcmp(a, b, sizeof(a)) == 0 && a[0].x == 0 && a[0].y == 0 && a[32].x == 100 && a[32].y == 0);
    float most = 0;
    for (int i = 0; i < 33; i++) most = fmaxf(most, fabsf(a[i].y));
    CHECK(most > 1 && most <= 40);
    opx_bolt_points(vec2(0, 0), vec2(100, 0), 0.2f, 8, b, 33);
    CHECK(memcmp(a, b, sizeof(a)) != 0);
    static Vec2 many[1000];
    opx_bolt_points(vec2(0, 0), vec2(100, 0), 0.2f, 8, many, 1000);
    CHECK(many[999].x == 100 && many[999].y == 0);

    OPXTrail t = {.seconds = 0.5f};
    for (int i = 0; i < 200; i++) opx_trail_add(&t, vec3((float)i * 2, 0, 0));
    CHECK(t.count == OPX_TRAIL_POINTS && t.points[0].x == 398);
    opx_trail_add(&t, vec3(398.5f, 0, 0));
    opx_trail_add(&t, vec3(396.3f, 0, 0));                               // close to the one before: only moves
    CHECK(t.count == OPX_TRAIL_POINTS && t.points[0].x > 396.2f && t.points[0].x < 396.4f);
    opx_trail_update(&t, 0.6f);
    CHECK(t.count == 0);

    OPXArt art = {.frameCount = 1};
    OPXArtPlayer p = {.art = &art};
    OPXGhosts g = {.every = 0.1f, .seconds = 0.25f};
    for (int i = 0; i < 4; i++) opx_ghosts_update(&g, true, &p, vec3((float)i, 0, 0), false, 0.11f);
    CHECK(g.count == 3 && g.images[2].feet.x == 3);
    opx_ghosts_update(&g, false, &p, vec3(0, 0, 0), false, 0.3f);
    CHECK(g.count == 0);
}

int main(void) {
    test_effects();
    test_clock();
    test_shapes();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
