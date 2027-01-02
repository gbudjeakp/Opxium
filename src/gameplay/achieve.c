#include "opxium/achieve.h"
#include "opxium/engine.h"
#include "../core/save_file.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FILE_NAME "_achievements"

static int find(const OPXAchievements* a, const char* id) {
    for (int i = 0; id && i < a->count; i++) if (strcmp(a->list[i].id, id) == 0) return i;
    return -1;
}

static int need_of(const OPXAchievement* a) { return a->need > 0 ? a->need : 1; }

static void store(const OPXAchievements* a) {
    // What the file has of achievements this version does not know stays in it
    cJSON* json = opx_save_file_read(&a->engine->project, FILE_NAME);
    if (!cJSON_IsObject(json)) { cJSON_Delete(json); json = cJSON_CreateObject(); }
    for (int i = 0; i < a->count; i++) {
        cJSON_DeleteItemFromObjectCaseSensitive(json, a->list[i].id);
        if (a->progress[i] > 0) cJSON_AddNumberToObject(json, a->list[i].id, a->progress[i]);
    }
    opx_save_file_write(&a->engine->project, FILE_NAME, json);
    cJSON_Delete(json);
}

static void move_on(OPXAchievements* a, int i, int amount) {
    const int need = need_of(&a->list[i]), before = a->progress[i];
    if (amount <= 0 || before >= need) return;
    a->progress[i] = amount > need - before ? need : before + amount;
    const bool done = a->progress[i] == need;
    // Counting to 1000 must not write a file 1000 times: about ten times on the way, and at the end
    if (done || a->progress[i] * 10 / need != before * 10 / need) store(a);
    if (a->set) a->set(&a->list[i], a->progress[i], need, a->data);
    if (done && a->unlocked) a->unlocked(&a->list[i], a->data);
}

static void heard(const char* name, const void* data, void* user) {
    OPXAchievements* a = user;
    (void)data;
    for (int i = 0; i < a->count; i++)
        if (a->list[i].event && strcmp(a->list[i].event, name) == 0) move_on(a, i, 1);
}

bool opx_achievements_open(OPXAchievements* a, OpxiumEngine* engine, const OPXAchievement* list, int count) {
    memset(a, 0, sizeof(*a));
    a->progress = calloc((size_t)(count > 0 ? count : 1), sizeof(int));
    if (!a->progress) return false;
    a->list   = list;
    a->count  = count;
    a->engine = engine;
    cJSON* json = opx_save_file_read(&engine->project, FILE_NAME);
    for (int i = 0; i < count; i++) {
        const cJSON* n = cJSON_GetObjectItemCaseSensitive(json, list[i].id);
        const int need = need_of(&list[i]);
        if (cJSON_IsNumber(n) && n->valuedouble > 0) a->progress[i] = n->valuedouble >= need ? need : (int)n->valuedouble;
    }
    cJSON_Delete(json);
    a->listener = opx_on(&engine->events, "*", heard, a);
    return true;
}

void opx_achievements_close(OPXAchievements* a) {
    if (a->engine) {
        opx_off(&a->engine->events, a->listener);
        store(a);
    }
    free(a->progress);
    memset(a, 0, sizeof(*a));
}

void opx_achievements_sync(OPXAchievements* a) {
    for (int i = 0; a->set && i < a->count; i++)
        if (a->progress[i] > 0) a->set(&a->list[i], a->progress[i], need_of(&a->list[i]), a->data);
}

void opx_achieve(OPXAchievements* a, const char* id, int amount) {
    const int i = find(a, id);
    if (i >= 0) move_on(a, i, amount);
    else fprintf(stderr, "[Opxium Achievements] There is none called %s\n", id ? id : "(none)");
}

int opx_achievement_progress(const OPXAchievements* a, const char* id) {
    const int i = find(a, id);
    return i >= 0 ? a->progress[i] : 0;
}

bool opx_achieved(const OPXAchievements* a, const char* id) {
    const int i = find(a, id);
    return i >= 0 && a->progress[i] >= need_of(&a->list[i]);
}
