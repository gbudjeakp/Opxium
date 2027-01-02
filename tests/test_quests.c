// Unit tests for quests, turns (order, reach, undo), cutscenes, achievements and jobs
#include "opxium/achieve.h"
#include "opxium/cutscene.h"
#include "opxium/engine.h"
#include "opxium/jobs.h"
#include "opxium/quest.h"
#include "opxium/save.h"
#include "opxium/story.h"
#include "opxium/turns.h"
#include <math.h>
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

// ── Quests ────────────────────────────────────────────────────────────────────

static int changes, finished;

static int is_wolf(const char* event, const void* data, int quest, int goal, void* game) {
    (void)event; (void)quest; (void)goal; (void)game;
    return strcmp(data, "wolf") == 0;
}

static void on_quest(OPXQuests* q, int quest, int goal, void* game) {
    (void)game;
    changes++;
    if (goal < 0 && opx_quest_state(q, q->defs[quest].id) == OPX_QUEST_DONE) finished++;
}

static const OPXQuestDef QUESTS[] = {
    {.id = "wolves", .title = "Wolves", .inOrder = true, .goals = {
        {.text = "Fell wolves", .event = "felled", .need = 2, .counts = is_wolf},
        {.text = "Tell the elder", .event = "talked"}}},
    {.id = "den", .after = {"wolves"}, .byItself = true, .goals = {
        {.text = "Find it", .event = "found"}, {.text = "A gem", .event = "gem", .optional = true}}},
    {.id = "errand", .again = true, .goals = {{.text = "Go", .event = "gone"}}},
};

static void test_quests(void) {
    OPXEvents events = {0};
    OPXQuests q;
    CHECK(opx_quests_init(&q, QUESTS, 3, NULL));
    q.changed = on_quest;
    opx_quests_listen(&q, &events);
    CHECK(opx_quest_state(&q, "wolves") == OPX_QUEST_READY && opx_quest_state(&q, "den") == OPX_QUEST_LOCKED);
    CHECK(!opx_quests_start(&q, "den") && !opx_quests_start(&q, "nothing"));
    opx_emit(&events, "felled", "wolf");
    CHECK(opx_goal_progress(&q, 0, 0) == 0);             // not started
    CHECK(opx_quests_start(&q, "wolves") && !opx_quests_start(&q, "wolves"));
    opx_emit(&events, "felled", "sheep");
    opx_emit(&events, "talked", NULL);                   // not its turn yet
    CHECK(opx_goal_progress(&q, 0, 0) == 0 && opx_goal_progress(&q, 0, 1) == 0);
    opx_emit(&events, "felled", "wolf");
    opx_emit(&events, "felled", "wolf");
    opx_emit(&events, "felled", "wolf");
    CHECK(opx_goal_progress(&q, 0, 0) == 2 && opx_goal_open(&q, 0, 1));

    OPXSave* save = opx_save_new();
    opx_quests_save(&q, save);
    opx_emit(&events, "talked", NULL);
    CHECK(opx_quest_state(&q, "wolves") == OPX_QUEST_DONE && finished == 1);
    CHECK(opx_quest_state(&q, "den") == OPX_QUEST_ACTIVE);   // started by itself
    opx_emit(&events, "found", NULL);
    CHECK(opx_quest_state(&q, "den") == OPX_QUEST_DONE);     // without the gem
    opx_quests_start(&q, "errand");
    opx_emit(&events, "gone", NULL);
    CHECK(opx_quest_state(&q, "errand") == OPX_QUEST_DONE && opx_quests_start(&q, "errand"));
    CHECK(opx_goal_progress(&q, 2, 0) == 0);
    opx_quests_fail(&q, "errand");
    CHECK(opx_quest_state(&q, "errand") == OPX_QUEST_FAILED);

    opx_quests_load(&q, save);
    CHECK(opx_quest_state(&q, "wolves") == OPX_QUEST_ACTIVE && opx_goal_progress(&q, 0, 0) == 2);
    CHECK(opx_quest_state(&q, "den") == OPX_QUEST_LOCKED && opx_quest_state(&q, "errand") == OPX_QUEST_READY);
    opx_quests_add(&q, "wolves", 0, -5);
    CHECK(opx_goal_progress(&q, 0, 0) == 0);
    opx_save_free(save);
    opx_quests_free(&q);
    changes = 0;
    opx_emit(&events, "felled", "wolf");                 // nobody listens any more
    CHECK(changes == 0);
}

// ── Turns ─────────────────────────────────────────────────────────────────────

static float speeds[4] = {1, 3, 2, 2};
static float by_speed(int who, void* data) { (void)data; return speeds[who]; }

static void test_turns(void) {
    OPXTurns t;
    opx_turns_begin(&t, by_speed, NULL);
    for (int i = 0; i < 4; i++) CHECK(opx_turns_add(&t, i));
    CHECK(!opx_turns_add(&t, 2));
    int next[6];
    CHECK(opx_turns_upcoming(&t, next, 6) == 6);
    CHECK(next[0] == 1 && next[1] == 2 && next[2] == 3 && next[3] == 0 && next[4] == 1);
    CHECK(opx_turns_next(&t) == 1 && opx_turns_next(&t) == 2);
    opx_turns_remove(&t, 3);
    CHECK(opx_turns_next(&t) == 0 && t.round == 1);
    CHECK(opx_turns_next(&t) == 1 && t.round == 2);
    for (int i = 0; i < 4; i++) opx_turns_remove(&t, i);
    CHECK(opx_turns_next(&t) == -1);

    opx_turns_begin(&t, by_speed, NULL);
    t.timeline = true;
    opx_turns_add(&t, 0);
    opx_turns_add(&t, 1);
    int had[2] = {0};
    for (int i = 0; i < 40; i++) had[opx_turns_next(&t)]++;
    CHECK(had[0] == 10 && had[1] == 30);                  // three times as fast
    opx_turns_delay(&t, 1, 5);
    for (int i = 0; i < 4; i++) CHECK(opx_turns_next(&t) == 0);
}

static float swamp(const OPXTilemap* map, OPXTileCoord from, OPXTileCoord to, void* data) {
    (void)from; (void)data;
    return opx_tilemap_is_blocked(map, to.x, to.y) ? -1.0f : opx_tilemap_at(map, to.x, to.y)->id == 1 ? 3.0f : 1.0f;
}

static void test_reach(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 9, 9, 16);
    OPXReach r;
    CHECK(opx_reach(&r, &map, (OPXTileCoord){4, 4}, 2, false, NULL, NULL));
    int count = 0;
    for (int i = 0; i < 81; i++) count += r.cost[i] >= 0;
    CHECK(count == 13);                                   // a diamond
    opx_reach_free(&r);

    opx_tilemap_fill_rect(&map, 5, 0, 1, 8, opx_tile(0, OPX_TILE_BLOCKED));
    opx_tilemap_set(&map, 5, 8, opx_tile(1, 0));
    CHECK(opx_reach(&r, &map, (OPXTileCoord){4, 7}, 4.5f, false, swamp, NULL));
    CHECK(opx_reach_cost(&r, (OPXTileCoord){5, 8}) == 4 && opx_reach_cost(&r, (OPXTileCoord){6, 8}) < 0);
    OPXTileCoord path[8];
    CHECK(opx_reach_path(&r, (OPXTileCoord){5, 8}, path, 8) == 3 && path[0].y == 7 && path[2].x == 5);
    CHECK(opx_reach_path(&r, (OPXTileCoord){5, 8}, path, 2) == -1 && opx_reach_path(&r, (OPXTileCoord){8, 8}, path, 8) == 0);
    opx_reach_free(&r);
    CHECK(opx_reach(&r, &map, (OPXTileCoord){4, 7}, 1.5f, true, NULL, NULL));
    CHECK(opx_reach_cost(&r, (OPXTileCoord){5, 8}) < 0);  // not past the corner of the wall
    CHECK(fabsf(opx_reach_cost(&r, (OPXTileCoord){3, 6}) - 1.41421f) < 0.001f);
    opx_reach_free(&r);
    CHECK(!opx_reach(&r, &map, (OPXTileCoord){-1, 0}, 5, false, NULL, NULL));
    opx_tilemap_destroy(&map);
}

static void test_undo(void) {
    OPXUndo u = {.most = 3};
    int board = 0;
    CHECK(!opx_undo_back(&u, &board, sizeof(board)));
    for (int i = 1; i <= 5; i++) { opx_undo_push(&u, &board, sizeof(board)); board = i; }
    CHECK(opx_undo_back(&u, &board, sizeof(board)) && board == 4);
    CHECK(opx_undo_back(&u, &board, sizeof(board)) && opx_undo_back(&u, &board, sizeof(board)) && board == 2);
    CHECK(!opx_undo_back(&u, &board, sizeof(board)));     // only three are kept
    CHECK(opx_undo_again(&u, &board, sizeof(board)) && opx_undo_again(&u, &board, sizeof(board)) && board == 4);
    opx_undo_push(&u, &board, sizeof(board));
    board = 9;
    CHECK(!opx_undo_again(&u, &board, sizeof(board)));
    CHECK(opx_undo_back(&u, &board, sizeof(board)) && board == 4);
    opx_undo_clear(&u);
}

// ── Cutscenes ─────────────────────────────────────────────────────────────────

static int  did, emitted;
static bool twice(OpxiumEngine* e, float time, bool skipping, void* data) {
    (void)e; (void)data;
    did++;
    return skipping || time >= 0.5f;
}
static void count_event(const char* name, const void* data, void* user) { (void)name; (void)data; (*(int*)user)++; }

static OpxiumEngine engine;

static void test_cutscene(void) {
    Vec3 a = vec3(0, 0, 0), b = a;
    OPXCutscene cut = {0};
    opx_on(&engine.events, "gate", count_event, &emitted);
    engine.camera = opx_camera_default();
    opx_cut_move(&cut, &a, vec3(10, 0, 0), 1);
    opx_cut_with(&cut);
    opx_cut_move(&cut, &b, vec3(0, 20, 0), 2);
    opx_cut_say(&cut, "Elder", "Late.", 0);
    opx_cut_event(&cut, "gate");
    opx_cut_do(&cut, twice, NULL);
    opx_cut_update(&cut, &engine, 0.5f);
    CHECK(fabsf(a.x - 5) < 0.001f && fabsf(b.y - 5) < 0.001f && !cut.text);
    opx_cut_update(&cut, &engine, 1);
    CHECK(a.x == 10 && fabsf(b.y - 15) < 0.001f);
    opx_cut_update(&cut, &engine, 1);
    CHECK(b.y == 20 && cut.text && strcmp(cut.text, "Late.") == 0 && strcmp(cut.speaker, "Elder") == 0);
    opx_cut_update(&cut, &engine, 5);
    CHECK(cut.text && emitted == 0);                      // waits for the player
    opx_cut_continue(&cut);
    opx_cut_update(&cut, &engine, 0.1f);
    CHECK(!cut.text && emitted == 1 && did == 1);
    opx_cut_update(&cut, &engine, 0.5f);
    opx_cut_update(&cut, &engine, 0.5f);
    CHECK(!opx_cut_running(&cut));

    // As text, and skipped
    opx_cut_actor(&cut, "elder", &a, NULL, NULL);
    CHECK(opx_cut_line(&cut, &engine, "walk elder 50 60 3"));
    CHECK(opx_cut_line(&cut, &engine, "and camera 100 200 1.5 2"));
    CHECK(opx_cut_line(&cut, &engine, "say Old Elder: Come: now"));
    CHECK(opx_cut_line(&cut, &engine, "emit gate"));
    CHECK(opx_cut_line(&cut, &engine, "wait 0.5") && cut.count == 5);
    CHECK(!opx_cut_line(&cut, &engine, "walk nobody 1 2 3") && !opx_cut_line(&cut, &engine, "dance") && cut.count == 5);
    opx_cut_update(&cut, &engine, 0.1f);
    opx_cut_skip(&cut, &engine);
    CHECK(a.x == 50 && a.y == 60 && engine.camera.position.x == 100 && engine.camera.zoom == 2 && emitted == 2 && !opx_cut_running(&cut));

    OPXStory* story = opx_story_parse("== start\n~ x = 7\n! walk elder {x} 2 1\nHello.\n* On -> next\n== next\n! emit gate\nBye.\n-> END\n", "test");
    CHECK(story != NULL);
    opx_cut_from_story(&cut, &engine, story);
    CHECK(cut.count == 1);
    OPXSave* save = opx_save_new();
    opx_story_save(story, save, "s");
    opx_story_choose(story, 0);
    CHECK(cut.count == 2);
    opx_story_load_save(story, save, "s");
    CHECK(cut.count == 2);                                // not done over by loading
    opx_cut_skip(&cut, &engine);
    CHECK(a.x == 7 && emitted == 3);
    opx_save_free(save);
    opx_story_free(story);
    opx_cut_clear(&cut);
}

// ── Achievements ──────────────────────────────────────────────────────────────

static int unlocked, told;
static void on_unlock(const OPXAchievement* a, void* data) { (void)a; (void)data; unlocked++; }
static void on_set(const OPXAchievement* a, int progress, int need, void* data) { (void)a; (void)data; (void)need; told = progress; }

static void test_achievements(void) {
    static const OPXAchievement LIST[] = {{.id = "first", .event = "felled"}, {.id = "ten", .event = "felled", .need = 10}, {.id = "secret"}};
    OPXAchievements a;
    CHECK(make_temp_dir(engine.project.root, sizeof(engine.project.root), "opxium-achieve"));
    CHECK(opx_achievements_open(&a, &engine, LIST, 3));
    a.unlocked = on_unlock;
    for (int i = 0; i < 4; i++) opx_emit(&engine.events, "felled", NULL);
    CHECK(unlocked == 1 && opx_achieved(&a, "first") && !opx_achieved(&a, "ten") && opx_achievement_progress(&a, "ten") == 4);
    opx_achievements_close(&a);
    CHECK(opx_achievements_open(&a, &engine, LIST, 3));
    CHECK(opx_achieved(&a, "first") && opx_achievement_progress(&a, "ten") == 4 && !opx_achieved(&a, "secret"));
    a.set = on_set;
    a.unlocked = on_unlock;
    opx_achieve(&a, "ten", 100);
    opx_achieve(&a, "ten", 1);
    CHECK(unlocked == 2 && told == 10);
    opx_achievements_close(&a);
    remove_temp_dir(engine.project.root);
}

// ── Jobs ──────────────────────────────────────────────────────────────────────

static int cells[100000];
static void fill(int from, int to, void* data) { for (int i = from; i < to; i++) cells[i] += i + *(int*)data; }
static void nested(int from, int to, void* data) { for (int i = from; i < to; i++) ((int*)data)[i]++; }
static void inside(int from, int to, void* data) { for (int i = from; i < to; i++) opx_jobs_for(1, 1, nested, (int*)data + i); }
static void slow(void* data) { int* n = data; for (int i = 0; i < 1000000; i++) *n = (*n * 7 + 1) & 0xFFFF; *n |= 0x10000; }

static void test_jobs(void) {
    CHECK(opx_jobs_threads() >= 1);
    int plus = 3;
    for (int round = 0; round < 50; round++) opx_jobs_for(100000, 0, fill, &plus);
    bool right = true;
    for (int i = 0; i < 100000; i++) right = right && cells[i] == (i + 3) * 50;
    CHECK(right);
    int hits[64] = {0};
    opx_jobs_for(64, 1, inside, hits);
    for (int i = 0; i < 64; i++) CHECK(hits[i] == 1);
    int values[20] = {0};
    OPXJob* jobs[20];
    for (int i = 0; i < 20; i++) jobs[i] = opx_job_start(slow, &values[i]);
    opx_jobs_for(100000, 100, fill, &plus);               // while those run
    for (int i = 0; i < 20; i++) { opx_job_wait(jobs[i]); CHECK(values[i] & 0x10000); }
    opx_jobs_stop();
    opx_jobs_stop();
    opx_jobs_for(100, 1, fill, &plus);                    // starts again
    opx_jobs_stop();
}

int main(void) {
    test_quests();
    test_turns();
    test_reach();
    test_undo();
    test_cutscene();
    test_achievements();
    test_jobs();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("Quest, turn, cutscene, achievement and job tests passed\n");
    return 0;
}
