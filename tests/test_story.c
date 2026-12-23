// Unit tests for stats (modifiers, limits, experience, checks) and story files (passages, choices,
// conditions, changes, checks, once, reloading and saving)
#include "opxium/save.h"
#include "opxium/stats.h"
#include "opxium/story.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "system.h"

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static bool near(double a, double b) { return fabs(a - b) < 1e-6; }

static void test_stats(void) {
    OPXStats s = {0};
    CHECK(opx_stat(&s, "missing") == 0 && !opx_stat_has(&s, "missing"));
    opx_stat_set(&s, "strength", 5);
    opx_stat_modify(&s, "strength", "sword", 3, 0);
    opx_stat_modify(&s, "strength", "rage", 0, 50);
    CHECK(near(opx_stat(&s, "strength"), 12));             // (5 + 3) * 1.5
    CHECK(near(opx_stat_base(&s, "strength"), 5));
    CHECK(opx_stat_modified_by(&s, "sword"));
    CHECK(opx_stat_unmodify(&s, "sword") == 1 && !opx_stat_modified_by(&s, "sword"));
    CHECK(near(opx_stat(&s, "strength"), 7.5));

    opx_stat_set(&s, "max_hp", 30);
    opx_stat_set(&s, "hp", 30);
    opx_stat_limit_by(&s, "hp", 0, "max_hp");
    CHECK(near(opx_stat_change(&s, "hp", 50), 30));        // no healing past the top
    CHECK(near(opx_stat_base(&s, "hp"), 30));              // and none banked either
    CHECK(near(opx_stat_change(&s, "hp", -100), 0));
    opx_stat_change(&s, "hp", 30);
    opx_stat_modify(&s, "max_hp", "ring", 0, -50);
    CHECK(near(opx_stat(&s, "hp"), 15));                   // the top came down
    opx_stat_unmodify(&s, "ring");
    opx_stat_limit(&s, "gold", 0, 99);
    opx_stat_change(&s, "gold", 150);
    CHECK(near(opx_stat(&s, "gold"), 99));

    OPXSave* save = opx_save_new();
    opx_stats_save(&s, save, "hero.");
    OPXStats t = {0};
    opx_stat_set(&t, "strength", 1);
    opx_stats_load(&t, save, "hero.");
    CHECK(near(opx_stat(&t, "strength"), 5));
    opx_save_free(save);
    CHECK(opx_stats_count(&s) == 4 && strcmp(opx_stats_name(&s, 0), "strength") == 0);
    opx_stats_free(&t);
    opx_stats_free(&s);
    CHECK(s.count == 0 && s.stats == NULL);
}

static void test_xp_and_checks(void) {
    OPXXp xp = opx_xp_make(100, 2);
    CHECK(xp.level == 1 && near(opx_xp_needed(&xp), 100));
    CHECK(opx_xp_add(&xp, 50) == 0 && near(opx_xp_progress(&xp), 0.5));
    CHECK(opx_xp_add(&xp, 300) == 2 && xp.level == 3 && near(xp.xp, 50));   // 100 then 200
    xp.maxLevel = 3;
    CHECK(opx_xp_add(&xp, 10000) == 0 && xp.level == 3 && near(opx_xp_progress(&xp), 1));

    CHECK(fabsf(opx_check_chance(10, 10) - 0.5f) < 1e-6f);
    CHECK(fabsf(opx_check_chance(12, 10) - 0.6f) < 1e-6f);
    CHECK(fabsf(opx_check_chance(100, 0) - 0.95f) < 1e-6f && fabsf(opx_check_chance(0, 100) - 0.05f) < 1e-6f);
    OPXRandom rng = opx_random_make(7);
    int wins = 0;
    for (int i = 0; i < 10000; i++) wins += opx_check(&rng, 14, 10).success;
    CHECK(wins > 6700 && wins < 7300);                     // about 70%
    OPXCheck c = opx_check_odds(&rng, 0.0f);
    CHECK(!c.success && !c.critical);
}

static const char* VILLAGE =
    "// a small village\n"
    "== start\n"
    "The village is quiet. You have {gold} gold.\n"
    "@Elder: Back again?\n"
    "if met_elder: @Elder: You know the way by now.\n"
    "~ met_elder = 1\n"
    "* Ask about the road -> road\n"
    "* Buy a sword [if gold >= 10] [~ gold -= 10, sword = 1] -> start\n"
    "* Bribe the guard [needs gold >= 50] -> gate\n"
    "* Climb the wall [check strength vs 12] -> over else fell\n"
    "* Rest [once] [~ hp = max_hp] -> start\n"
    "\n"
    "== road\n"
    "It goes north. You have been here {road} times.\n"
    "-> start_again\n"
    "== start_again\n"
    "~ gold += 5\n"
    "* Back -> start\n"
    "* Stop -> END\n"
    "== gate\n"
    "-> END\n"
    "== over\n"
    "You are over.\n"
    "* Back -> start\n"
    "== fell\n"
    "~ hp -= 3\n"
    "* Back -> start\n";

static void test_story(void) {
    OPXStory* st = opx_story_parse(VILLAGE, "village");
    CHECK(st != NULL);
    if (!st) return;
    OPXStats hero = {0};
    opx_stat_set(&hero, "strength", 12);
    opx_stat_set(&hero, "max_hp", 20);
    opx_stat_set(&hero, "hp", 10);
    opx_story_set(st, "gold", 12);
    opx_story_use_stats(st, &hero);

    CHECK(strcmp(opx_story_passage(st), "start") == 0);
    CHECK(opx_story_line_count(st) == 2);
    CHECK(strcmp(opx_story_line(st, 0).text, "The village is quiet. You have 12 gold.") == 0);
    CHECK(opx_story_line(st, 0).speaker == NULL);
    CHECK(strcmp(opx_story_line(st, 1).speaker, "Elder") == 0 && strcmp(opx_story_line(st, 1).text, "Back again?") == 0);
    CHECK(opx_story_choice_count(st) == 5);
    OPXStoryChoice bribe = opx_story_choice(st, 2);
    CHECK(!bribe.enabled && strcmp(bribe.needs, "gold >= 50") == 0);
    CHECK(!opx_story_choose(st, 2));
    CHECK(fabsf(opx_story_choice(st, 3).chance - 0.5f) < 1e-6f);   // 12 vs 12
    CHECK(opx_story_choice(st, 0).chance < 0);

    // Buy the sword: the changes, then the passage again, which now knows the elder
    CHECK(opx_story_choose(st, 1));
    CHECK(near(opx_story_get(st, "gold"), 2) && near(opx_story_get(st, "sword"), 1));
    CHECK(opx_story_line_count(st) == 3);
    CHECK(opx_story_choice_count(st) == 4);                         // can no longer afford a sword
    CHECK(near(opx_story_get(st, "start"), 2));                     // reached twice

    // Rest once: hp is a stat, so the story changes the stat
    CHECK(opx_story_choose(st, 3));
    CHECK(near(opx_stat(&hero, "hp"), 20));
    for (int i = 0; i < opx_story_choice_count(st); i++)
        CHECK(strcmp(opx_story_choice(st, i).text, "Rest") != 0);   // gone for good

    // The road leads straight on, keeping its lines, and counts its visits
    CHECK(opx_story_choose(st, 0));
    CHECK(strcmp(opx_story_passage(st), "start_again") == 0);
    CHECK(strcmp(opx_story_line(st, 0).text, "It goes north. You have been here 1 times.") == 0);
    CHECK(near(opx_story_get(st, "gold"), 7));

    // A check: fixed odds make it certain either way
    opx_story_go(st, "start");
    opx_stat_set(&hero, "strength", 100);
    opx_story_go(st, "start");
    int climb = -1;
    for (int i = 0; i < opx_story_choice_count(st); i++)
        if (strcmp(opx_story_choice(st, i).text, "Climb the wall") == 0) climb = i;
    CHECK(climb >= 0);
    OPXRandom rng = opx_random_make(3);
    opx_story_use_random(st, &rng);
    int over = 0, fell = 0;
    for (int i = 0; i < 200; i++) {
        opx_story_go(st, "start");
        opx_story_choose(st, climb);
        OPXCheck c;
        CHECK(opx_story_last_check(st, &c));
        if (strcmp(opx_story_passage(st), "over") == 0) { over++; CHECK(c.success && near(opx_story_get(st, "check"), 1)); }
        if (strcmp(opx_story_passage(st), "fell") == 0) { fell++; CHECK(!c.success); }
    }
    CHECK(over > 170 && fell > 0 && over + fell == 200);           // 95%

    // Expressions
    CHECK(near(opx_story_eval(st, "1 + 2 * 3"), 7) && near(opx_story_eval(st, "(1 + 2) * 3"), 9));
    CHECK(near(opx_story_eval(st, "not 0 and (2 > 1 or false)"), 1));
    CHECK(near(opx_story_eval(st, "max(3, 8) - min(3, 8) % 2"), 7));
    CHECK(near(opx_story_eval(st, "never_set"), 0));
    double r = opx_story_eval(st, "random(1, 6)");
    CHECK(r >= 1 && r <= 6);

    // Saving keeps the passage and the numbers as they were when it was reached
    opx_story_go(st, "start_again");                                // +5 gold on the way in
    double gold = opx_story_get(st, "gold");
    OPXSave* save = opx_save_new();
    opx_story_save(st, save, "story.");
    opx_story_restart(st);
    CHECK(near(opx_story_get(st, "gold"), 0) && strcmp(opx_story_passage(st), "start") == 0);
    CHECK(opx_story_load_save(st, save, "story."));
    CHECK(strcmp(opx_story_passage(st), "start_again") == 0 && near(opx_story_get(st, "gold"), gold));
    opx_save_free(save);

    // The end
    CHECK(opx_story_choose(st, 1) && opx_story_ended(st) && opx_story_choice_count(st) == 0);
    opx_story_free(st);
    opx_stats_free(&hero);
}

static void test_mistakes(void) {
    CHECK(opx_story_parse("== a\n* Go -> nowhere\n", "bad") == NULL);
    CHECK(opx_story_parse("== a\n~ gold +\n", "bad") == NULL);
    CHECK(opx_story_parse("== a\n* Go [sometimes] -> a\n", "bad") == NULL);
    CHECK(opx_story_parse("== a\n* Go\n", "bad") == NULL);
    CHECK(opx_story_parse("== a\n== a\n", "bad") == NULL);
    CHECK(opx_story_parse("== a\nif x > 1 text\n", "bad") == NULL);
    OPXStory* st = opx_story_parse("Hello\n* Bye -> END\n", "plain");   // no header: "start"
    CHECK(st && strcmp(opx_story_passage(st), "start") == 0 && !opx_story_ended(st));
    opx_story_free(st);
}

static void write_file(const char* path, const char* text) {
    FILE* f = fopen(path, "w");
    if (!f) return;
    fputs(text, f);
    fclose(f);
}

static void test_reload(void) {
    char dir[1024], path[1100];
    if (!make_temp_dir(dir, sizeof(dir), "opx_story")) return;
    snprintf(path, sizeof(path), "%s/road.story", dir);
    write_file(path, "== start\n~ coins += 1\nOld text {coins}\n* Again -> start\n");
    OPXStory* st = opx_story_load(path);
    CHECK(st && opx_story_choose(st, 0));
    if (!st) return;
    CHECK(near(opx_story_get(st, "coins"), 2));
    CHECK(!opx_story_reload_if_changed(st));                        // nothing changed yet
    write_file(path, "== start\n~ coins += 1\nNew text {coins} and more\n* Again -> start\n");
    CHECK(opx_story_reload_if_changed(st));
    CHECK(strcmp(opx_story_line(st, 0).text, "New text 2 and more") == 0);   // played again, not counted twice
    write_file(path, "== start\n* Broken -> nowhere at all\n");
    CHECK(!opx_story_reload_if_changed(st) && opx_story_error(st)[0] != '\0');
    CHECK(strcmp(opx_story_line(st, 0).text, "New text 2 and more") == 0);   // the old story stays
    opx_story_free(st);
    remove_temp_dir(dir);
}

int main(void) {
    test_stats();
    test_xp_and_checks();
    test_story();
    test_mistakes();
    test_reload();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("stats and story: all passed\n");
    return 0;
}
