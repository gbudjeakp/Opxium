#include "opxium/quest.h"
#include "opxium/save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct OPXQuestNow_ {
    OPXQuestState state;
    int           progress[OPX_QUEST_GOALS];
} Now;

int opx_goal_count(const OPXQuestDef* def) {
    int n = 0;
    while (n < OPX_QUEST_GOALS && def->goals[n].text) n++;
    return n;
}

int opx_quests_find(const OPXQuests* q, const char* id) {
    for (int i = 0; id && i < q->count; i++)
        if (strcmp(q->defs[i].id, id) == 0) return i;
    return -1;
}

int opx_goal_need(const OPXQuests* q, int quest, int goal) {
    const int need = q->defs[quest].goals[goal].need;
    return need > 0 ? need : 1;
}

int  opx_goal_progress(const OPXQuests* q, int quest, int goal) { return q->now[quest].progress[goal]; }
bool opx_goal_done(const OPXQuests* q, int quest, int goal) { return q->now[quest].progress[goal] >= opx_goal_need(q, quest, goal); }

bool opx_goal_open(const OPXQuests* q, int quest, int goal) {
    if (q->now[quest].state != OPX_QUEST_ACTIVE) return false;
    if (q->defs[quest].inOrder)
        for (int i = 0; i < goal; i++)
            if (!q->defs[quest].goals[i].optional && !opx_goal_done(q, quest, i)) return false;
    return true;
}

static void tell(OPXQuests* q, int quest, int goal) {
    if (q->changed) q->changed(q, quest, goal, q->game);
}

static bool allowed(const OPXQuests* q, int quest) {
    for (int i = 0; i < OPX_QUEST_AFTER && q->defs[quest].after[i]; i++) {
        const int other = opx_quests_find(q, q->defs[quest].after[i]);
        if (other < 0 || q->now[other].state != OPX_QUEST_DONE) return false;
    }
    return true;
}

static void begin(OPXQuests* q, int quest) {
    memset(q->now[quest].progress, 0, sizeof(q->now[quest].progress));
    q->now[quest].state = OPX_QUEST_ACTIVE;
    tell(q, quest, -1);
}

// Opens what has just become possible
static void unlock(OPXQuests* q) {
    for (int i = 0; i < q->count; i++) {
        if (q->now[i].state != OPX_QUEST_LOCKED || !allowed(q, i)) continue;
        q->now[i].state = OPX_QUEST_READY;
        if (q->defs[i].byItself) begin(q, i);
        else tell(q, i, -1);
    }
}

static void finish(OPXQuests* q, int quest) {
    q->now[quest].state = OPX_QUEST_DONE;
    tell(q, quest, -1);
    unlock(q);
}

bool opx_quests_init(OPXQuests* q, const OPXQuestDef* defs, int count, void* game) {
    memset(q, 0, sizeof(*q));
    q->now = calloc((size_t)(count > 0 ? count : 1), sizeof(Now));
    if (!q->now) return false;
    q->defs  = defs;
    q->count = count;
    q->game  = game;
    for (int i = 0; i < count; i++)
        for (int k = 0; k < OPX_QUEST_AFTER && defs[i].after[k]; k++)
            if (opx_quests_find(q, defs[i].after[k]) < 0)
                fprintf(stderr, "[Opxium Quests] %s waits for %s, which is not a quest\n", defs[i].id, defs[i].after[k]);
    unlock(q);
    return true;
}

void opx_quests_free(OPXQuests* q) {
    if (q->events) opx_off(q->events, q->listener);
    free(q->now);
    memset(q, 0, sizeof(*q));
}

static void heard(const char* name, const void* data, void* user) { opx_quests_event(user, name, data); }

void opx_quests_listen(OPXQuests* q, OPXEvents* events) {
    if (q->events) opx_off(q->events, q->listener);
    q->events   = events;
    q->listener = events ? opx_on(events, "*", heard, q) : 0;
}

OPXQuestState opx_quest_state(const OPXQuests* q, const char* id) {
    const int i = opx_quests_find(q, id);
    return i < 0 ? OPX_QUEST_LOCKED : q->now[i].state;
}

bool opx_quests_start(OPXQuests* q, const char* id) {
    const int i = opx_quests_find(q, id);
    if (i < 0) return false;
    const OPXQuestState s = q->now[i].state;
    if (s != OPX_QUEST_READY && !(q->defs[i].again && (s == OPX_QUEST_DONE || s == OPX_QUEST_FAILED))) return false;
    begin(q, i);
    return true;
}

void opx_quests_fail(OPXQuests* q, const char* id) {
    const int i = opx_quests_find(q, id);
    if (i < 0 || q->now[i].state != OPX_QUEST_ACTIVE) return;
    q->now[i].state = OPX_QUEST_FAILED;
    tell(q, i, -1);
}

void opx_quests_finish(OPXQuests* q, const char* id) {
    const int i = opx_quests_find(q, id);
    if (i >= 0 && q->now[i].state != OPX_QUEST_DONE) finish(q, i);
}

static void add(OPXQuests* q, int quest, int goal, int amount) {
    int* at = &q->now[quest].progress[goal];
    const int need = opx_goal_need(q, quest, goal), before = *at;
    const long long sum = (long long)before + amount;
    *at = sum < 0 ? 0 : sum > need ? need : (int)sum;
    if (*at == before) return;
    tell(q, quest, goal);
    if (q->now[quest].state != OPX_QUEST_ACTIVE) return;   // `changed` ended it
    const int goals = opx_goal_count(&q->defs[quest]);
    for (int g = 0; g < goals; g++)
        if (!q->defs[quest].goals[g].optional && !opx_goal_done(q, quest, g)) return;
    finish(q, quest);
}

void opx_quests_add(OPXQuests* q, const char* id, int goal, int amount) {
    const int i = opx_quests_find(q, id);
    if (i >= 0 && goal >= 0 && goal < opx_goal_count(&q->defs[i]) && opx_goal_open(q, i, goal)) add(q, i, goal, amount);
}

void opx_quests_event(OPXQuests* q, const char* event, const void* data) {
    for (int i = 0; i < q->count; i++) {
        // Which goals are open is decided before any moves, so one event never counts for two in a row
        bool open[OPX_QUEST_GOALS] = {false};
        const int goals = opx_goal_count(&q->defs[i]);
        for (int g = 0; g < goals; g++) open[g] = opx_goal_open(q, i, g) && !opx_goal_done(q, i, g);
        for (int g = 0; g < goals && q->now[i].state == OPX_QUEST_ACTIVE; g++) {
            const OPXGoal* goal = &q->defs[i].goals[g];
            if (!open[g] || !goal->event || strcmp(goal->event, event) != 0) continue;
            const int amount = goal->counts ? goal->counts(event, data, i, g, q->game) : 1;
            if (amount) add(q, i, g, amount);
        }
    }
}

void opx_quests_save(const OPXQuests* q, OPXSave* save) {
    opx_save_remove(save, "quests");
    OPXSave* group = opx_save_group(save, "quests");
    for (int i = 0; group && i < q->count; i++) {
        OPXSave* one = opx_save_group(group, q->defs[i].id);
        double progress[OPX_QUEST_GOALS];
        for (int g = 0; g < OPX_QUEST_GOALS; g++) progress[g] = q->now[i].progress[g];
        opx_save_set_number(one, "state", q->now[i].state);
        opx_save_set_numbers(one, "goals", progress, opx_goal_count(&q->defs[i]));
    }
}

void opx_quests_load(OPXQuests* q, const OPXSave* save) {
    const OPXSave* group = opx_save_get_group(save, "quests");
    for (int i = 0; i < q->count; i++) {
        const OPXSave* one = opx_save_get_group(group, q->defs[i].id);
        double progress[OPX_QUEST_GOALS] = {0};
        opx_save_numbers(one, "goals", progress, OPX_QUEST_GOALS);
        const double state = opx_save_number(one, "state", OPX_QUEST_LOCKED);
        q->now[i].state = state >= 0 && state <= OPX_QUEST_FAILED ? (OPXQuestState)state : OPX_QUEST_LOCKED;
        for (int g = 0; g < OPX_QUEST_GOALS; g++)
            q->now[i].progress[g] = progress[g] > 0 && progress[g] < 1e9 ? (int)progress[g] : 0;
    }
    unlock(q);   // quests that are new since the save
}
