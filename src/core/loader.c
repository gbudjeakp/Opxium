#include "opxium/loading.h"
#include "opxium/level.h"
#include "../art/art_internal.h"
#include "loader.h"
#include "platform.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// One more thread reads files. Only the game's own thread uses the engine, the GPU and the list of jobs;
// the other looks at one job at a time, and `state` says whose it is.

#define FRAME_BUDGET 0.004   // seconds a frame for handing pictures to the GPU; at least one is done

typedef enum { WAITING, READING, READ } JobState;

typedef struct Job {
    struct Job*    next;
    JobState       state;
    bool           texture;
    char           name[OPX_ASSET_KEY_MAX];
    char           path[OPX_PATH_MAX];
    OPXArtCut      cut;
    OPXArt         art;       // what was read
    unsigned char* pixels;
    int            width, height;
    bool           ok;
} Job;

typedef struct OPXLoader {
    OPXPlatformLock*   lock;
    OPXPlatformThread* thread;
    Job*               jobs;       // oldest first
    bool               stop;
    int                asked, done;
} OPXLoader;

static void read_job(Job* job) {
    if (job->texture) {
        job->pixels = opx_art_read_png(job->path, &job->width, &job->height);
        job->ok = job->pixels != NULL;
    } else {
        job->ok = opx_art_load(&job->art, job->path, job->cut);
    }
}

static void work(void* data) {
    OPXLoader* l = data;
    opx_platform_lock(l->lock);
    while (!l->stop) {
        Job* job = l->jobs;
        while (job && job->state != WAITING) job = job->next;
        if (!job) { opx_platform_wait(l->lock); continue; }
        job->state = READING;
        opx_platform_unlock(l->lock);
        read_job(job);
        opx_platform_lock(l->lock);
        job->state = READ;
        opx_platform_wake(l->lock);
    }
    opx_platform_unlock(l->lock);
    opx_art_forget_packed();
}

static OPXLoader* loader_of(OpxiumEngine* engine) {
    if (engine->loader) return engine->loader;
    OPXLoader* l = calloc(1, sizeof(OPXLoader));
    if (!l) return NULL;
    l->lock = opx_platform_lock_make();
    engine->loader = l;
    opx_art_reading_ahead(true);
    l->thread = l->lock ? opx_platform_thread_start(work, l) : NULL;   // without one, files are read when asked for
    return l;
}

static bool same(const Job* job, bool texture, const char* name, OPXArtCut cut) {
    return job->texture == texture && strcmp(job->name, name) == 0 &&
           (texture || (job->cut.cellW == cut.cellW && job->cut.cellH == cut.cellH && job->cut.spacing == cut.spacing));
}

static void ask(OpxiumEngine* engine, bool texture, const char* name, OPXArtCut cut) {
    if (!engine->spritesReady || !name || strlen(name) >= OPX_ASSET_KEY_MAX) return;
    if (texture ? opx_assetmap_find(&engine->textureCache, name, NULL) : opx_assets_has_art(engine, name, cut)) return;
    OPXLoader* l = loader_of(engine);
    if (!l || !l->thread) return;
    for (Job* j = l->jobs; j; j = j->next) if (same(j, texture, name, cut)) return;   // only this thread changes the list
    Job* job = calloc(1, sizeof(Job));
    if (!job || !opx_assets_path(engine, name, job->path, sizeof(job->path)) || !opx_art_exists(job->path)) {
        free(job);   // whoever asks for it in earnest is told what is wrong
        return;
    }
    job->texture = texture;
    job->cut = cut;
    snprintf(job->name, sizeof(job->name), "%s", name);

    opx_platform_lock(l->lock);
    if (!l->jobs) l->asked = l->done = 0;
    Job** end = &l->jobs;
    while (*end) end = &(*end)->next;
    *end = job;
    l->asked++;
    opx_platform_wake(l->lock);
    opx_platform_unlock(l->lock);
}

static void discard(Job* job) {
    if (job->ok && !job->texture) opx_art_free(&job->art);
    free(job->pixels);
    free(job);
}

// Takes a job off the list; the lock is held
static void unlink_job(OPXLoader* l, Job* job) {
    for (Job** at = &l->jobs; *at; at = &(*at)->next)
        if (*at == job) { *at = job->next; break; }
    l->done++;
}

// Hands a job that has been read, and taken off the list, to the engine. False if it could not be read.
static bool finish(OpxiumEngine* engine, Job* job) {
    const bool ok = job->ok;
    if (ok && job->texture) opx_assets_take_texture(engine, job->name, job->path, job->width, job->height, job->pixels);
    else if (ok) { opx_assets_take_art(engine, job->name, job->path, job->cut, &job->art); job->ok = false; }   // it is the engine's now
    discard(job);
    return ok;
}

static bool claim(OpxiumEngine* engine, bool texture, const char* name, OPXArtCut cut) {
    OPXLoader* l = engine->loader;
    if (!l || !l->thread || !name) return false;
    opx_platform_lock(l->lock);
    Job* job = l->jobs;
    while (job && !same(job, texture, name, cut)) job = job->next;
    while (job && job->state == READING) opx_platform_wait(l->lock);
    if (job) unlink_job(l, job);
    opx_platform_unlock(l->lock);
    if (!job) return false;
    if (job->state == WAITING) { discard(job); return false; }   // not begun: reading it here is as quick
    return finish(engine, job);
}

bool opx_loader_claim_art(OpxiumEngine* engine, const char* relative, OPXArtCut cut) { return claim(engine, false, relative, cut); }
bool opx_loader_claim_texture(OpxiumEngine* engine, const char* relative) { return claim(engine, true, relative, (OPXArtCut){0}); }

void opx_loader_update(OpxiumEngine* engine) {
    OPXLoader* l = engine->loader;
    if (!l || !l->thread) return;
    const double until = glfwGetTime() + FRAME_BUDGET;
    do {
        opx_platform_lock(l->lock);
        Job* job = l->jobs;
        while (job && job->state != READ) job = job->next;
        if (job) unlink_job(l, job);
        opx_platform_unlock(l->lock);
        if (!job) return;
        finish(engine, job);
    } while (glfwGetTime() < until);
}

void opx_loader_free(OpxiumEngine* engine) {
    OPXLoader* l = engine->loader;
    if (!l) return;
    if (l->thread) {
        opx_platform_lock(l->lock);
        l->stop = true;
        opx_platform_wake(l->lock);
        opx_platform_unlock(l->lock);
        opx_platform_thread_join(l->thread);
    }
    opx_art_reading_ahead(false);
    while (l->jobs) { Job* next = l->jobs->next; discard(l->jobs); l->jobs = next; }
    opx_platform_lock_free(l->lock);
    free(l);
    engine->loader = NULL;
}

// ── For games ─────────────────────────────────────────────────────────────────

void opx_preload_art(OpxiumEngine* engine, const char* relative) { ask(engine, false, relative, (OPXArtCut){0}); }

void opx_preload_sheet(OpxiumEngine* engine, const char* relative, int cellW, int cellH, int spacing) {
    if (cellW <= 0 || cellH <= 0) { opx_preload_art(engine, relative); return; }
    ask(engine, false, relative, (OPXArtCut){cellW, cellH, spacing > 0 ? spacing : 0});
}

void opx_preload_texture(OpxiumEngine* engine, const char* relative) { ask(engine, true, relative, (OPXArtCut){0}); }

void opx_preload_scene(OpxiumEngine* engine, const char* name) {
    if (!name) return;
    const OPXLevelEntry* entry = opx_level_find(engine, name);
    if (entry) {
        if (entry->level->tiles && !entry->level->pixels)
            opx_preload_sheet(engine, entry->level->tiles, entry->level->tileW, entry->level->tileH, entry->level->tileSpacing);
        return;
    }
    char file[OPX_SCENE_NAME_MAX + 8];
    if (snprintf(file, sizeof(file), "%s.json", name) >= (int)sizeof(file)) return;
    char* text = opx_project_read_file(&engine->project, OPX_DIR_SCENES, file, NULL);
    cJSON* doc = text ? cJSON_Parse(text) : NULL;
    const cJSON* picture = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(doc, "tileset"), "texture");
    if (cJSON_IsString(picture)) opx_preload_texture(engine, picture->valuestring);
    cJSON_Delete(doc);
    free(text);
}

bool opx_loading(const OpxiumEngine* engine) { return engine->loader && engine->loader->jobs; }

float opx_loading_progress(const OpxiumEngine* engine) {
    const OPXLoader* l = engine->loader;
    return opx_loading(engine) && l->asked > 0 ? (float)l->done / (float)l->asked : 1.0f;
}
