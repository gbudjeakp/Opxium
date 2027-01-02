#include "opxium/chunks.h"
#include "opxium/jobs.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct { OPXChunkRules rules; int x, y; void* made; } Making;
typedef struct { int x, y; bool there; OPXJob* job; Making* making; void* made; float away; } Chunk;

struct OPXChunks {
    OPXChunkRules rules;
    Chunk*        list;
    int           count, capacity;
};

static void make_one(void* data) {
    Making* m = data;
    m->made = m->rules.make(m->rules.game, m->x, m->y);
}

OPXChunks* opx_chunks_make(const OPXChunkRules* rules) {
    OPXChunks* c = rules->size > 0 ? calloc(1, sizeof(OPXChunks)) : NULL;
    if (!c) return NULL;
    c->rules = *rules;
    if (c->rules.leave < c->rules.reach) c->rules.leave = c->rules.reach + c->rules.size * 0.5f;
    if (c->rules.perFrame <= 0) c->rules.perFrame = 2;
    return c;
}

// Takes what the other thread made; waits for it if it is not done
static void finish(Chunk* k) {
    if (!k->job) return;
    opx_job_wait(k->job);
    k->job = NULL;
    k->made = k->making->made;
    free(k->making);
    k->making = NULL;
}

static void let_go(OPXChunks* c, Chunk* k) {
    finish(k);
    // One that never came is handed over too, or what was made for it would be lost
    if (c->rules.go && (k->there || k->made)) c->rules.go(c->rules.game, k->x, k->y, k->made);
}

void opx_chunks_free(OPXChunks* c) {
    if (!c) return;
    for (int i = 0; i < c->count; i++) let_go(c, &c->list[i]);
    free(c->list);
    free(c);
}

// From the nearest player to the nearest edge of the square
static float away(const OPXChunks* c, int x, int y, const Vec2* players, int count) {
    const float s = c->rules.size, left = (float)x * s, top = (float)y * s;
    float best = INFINITY;
    for (int i = 0; i < count; i++)
        best = fminf(best, vec2_dist(players[i], vec2(opx_clamp(players[i].x, left, left + s), opx_clamp(players[i].y, top, top + s))));
    return best;
}

static Chunk* find(const OPXChunks* c, int x, int y) {
    for (int i = 0; i < c->count; i++) if (c->list[i].x == x && c->list[i].y == y) return &c->list[i];
    return NULL;
}

static int nearest_first(const void* a, const void* b) {
    const float x = ((const Chunk*)a)->away, y = ((const Chunk*)b)->away;
    return (x > y) - (x < y);
}

static void update(OPXChunks* c, const Vec2* players, int count, bool all) {
    for (int i = 0; i < c->count;) {
        c->list[i].away = away(c, c->list[i].x, c->list[i].y, players, count);
        if (c->list[i].away <= c->rules.leave) { i++; continue; }
        Chunk gone = c->list[i];
        c->list[i] = c->list[--c->count];
        let_go(c, &gone);
    }
    for (int p = 0; p < count; p++) {
        int x0, y0, x1, y1;
        opx_chunks_at(c, vec2(players[p].x - c->rules.reach, players[p].y - c->rules.reach), &x0, &y0);
        opx_chunks_at(c, vec2(players[p].x + c->rules.reach, players[p].y + c->rules.reach), &x1, &y1);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                const float far_ = away(c, x, y, players, count);
                if (far_ > c->rules.reach || find(c, x, y)) continue;
                if (c->count == c->capacity) {
                    const int bigger = c->capacity ? c->capacity * 2 : 32;
                    Chunk* grown = realloc(c->list, sizeof(Chunk) * (size_t)bigger);
                    if (!grown) return;
                    c->list = grown;
                    c->capacity = bigger;
                }
                c->list[c->count++] = (Chunk){.x = x, .y = y, .away = far_};
            }
    }
    qsort(c->list, (size_t)c->count, sizeof(Chunk), nearest_first);

    int making = 0, came = 0;
    for (int i = 0; i < c->count; i++) making += c->list[i].job != NULL;
    for (int i = 0; i < c->count; i++) {
        // By its place: `come` may look at the list, but only an update changes it
        Chunk* k = &c->list[i];
        if (k->there) continue;
        if (c->rules.make && !k->job && !k->made && !all && making < opx_jobs_threads()) {
            k->making = malloc(sizeof(Making));
            if (k->making) {
                *k->making = (Making){c->rules, k->x, k->y, NULL};
                k->job = opx_job_start(make_one, k->making);
                if (!k->job) { free(k->making); k->making = NULL; }
                else making++;
            }
        }
        if (!all && (came >= c->rules.perFrame || (k->job && !opx_job_done(k->job)) || (c->rules.make && !k->job))) continue;
        if (k->job) finish(k);
        else if (c->rules.make) k->made = c->rules.make(c->rules.game, k->x, k->y);
        k->there = true;
        came++;
        if (c->rules.come) c->rules.come(c->rules.game, k->x, k->y, k->made);
    }
}

void opx_chunks_update(OPXChunks* c, const Vec2* players, int count) { update(c, players, count, false); }
void opx_chunks_update_all(OPXChunks* c, const Vec2* players, int count) { update(c, players, count, true); }

void opx_chunks_at(const OPXChunks* c, Vec2 at, int* x, int* y) {
    *x = (int)floorf(at.x / c->rules.size);
    *y = (int)floorf(at.y / c->rules.size);
}

bool opx_chunks_there(const OPXChunks* c, Vec2 at) {
    int x, y;
    opx_chunks_at(c, at, &x, &y);
    const Chunk* k = find(c, x, y);
    return k && k->there;
}

void* opx_chunks_made(const OPXChunks* c, int x, int y) {
    const Chunk* k = find(c, x, y);
    return k && k->there ? k->made : NULL;
}

int opx_chunks_count(const OPXChunks* c) {
    int n = 0;
    for (int i = 0; i < c->count; i++) n += c->list[i].there;
    return n;
}
