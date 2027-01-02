#include "opxium/turns.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// ── Whose turn ────────────────────────────────────────────────────────────────

static float score_of(const OPXTurns* t, int who) { return t->score ? t->score(who, t->data) : 1.0f; }

// How long someone waits between two turns on a timeline
static double wait_of(const OPXTurns* t, int who) { return 1.0 / fmax(score_of(t, who), 1e-4); }

void opx_turns_begin(OPXTurns* t, OPXTurnFn score, void* data) {
    memset(t, 0, sizeof(*t));
    t->score   = score;
    t->data    = data;
    t->round   = 1;
    t->current = -1;
}

static int place_of(const OPXTurns* t, int who) {
    for (int i = 0; i < t->count; i++) if (t->list[i].who == who) return i;
    return -1;
}

bool opx_turns_add(OPXTurns* t, int who) {
    if (t->count == OPX_MAX_TURNS || place_of(t, who) >= 0) return false;
    t->list[t->count].who = who;
    t->list[t->count].had = false;
    t->list[t->count].due = t->now + wait_of(t, who);
    t->count++;
    return true;
}

void opx_turns_remove(OPXTurns* t, int who) {
    const int i = place_of(t, who);
    if (i < 0) return;
    memmove(&t->list[i], &t->list[i + 1], sizeof(t->list[0]) * (size_t)(t->count - i - 1));
    t->count--;
    if (t->current == who) t->current = -1;
}

int opx_turns_next(OPXTurns* t) {
    if (t->count == 0) return t->current = -1;
    int best = -1;
    if (t->timeline) {
        for (int i = 0; i < t->count; i++) if (best < 0 || t->list[i].due < t->list[best].due) best = i;
        t->now = fmax(t->now, t->list[best].due);
        t->list[best].due = t->now + wait_of(t, t->list[best].who);
        return t->current = t->list[best].who;
    }
    for (int pass = 0; pass < 2 && best < 0; pass++) {
        float most = 0;
        for (int i = 0; i < t->count; i++) {
            if (t->list[i].had) continue;
            const float s = score_of(t, t->list[i].who);
            if (best < 0 || s > most) { best = i; most = s; }   // the one added first wins a tie
        }
        if (best < 0) {   // everyone has been: a new round
            for (int i = 0; i < t->count; i++) t->list[i].had = false;
            t->round++;
        }
    }
    t->list[best].had = true;
    return t->current = t->list[best].who;
}

int opx_turns_upcoming(const OPXTurns* t, int* out, int most) {
    OPXTurns copy = *t;
    int n = 0;
    while (n < most && copy.count > 0) out[n++] = opx_turns_next(&copy);
    return n;
}

void opx_turns_delay(OPXTurns* t, int who, float amount) {
    const int i = place_of(t, who);
    if (i >= 0) t->list[i].due = fmax(t->list[i].due + amount, t->now);
}

// ── Reach ─────────────────────────────────────────────────────────────────────

typedef struct { float cost; int tile; } Open;
typedef struct { Open* items; int count, capacity; } Heap;

static bool heap_push(Heap* h, Open o) {
    if (h->count == h->capacity) {
        const int bigger = h->capacity ? h->capacity * 2 : 256;
        Open* grown = realloc(h->items, sizeof(Open) * (size_t)bigger);
        if (!grown) return false;
        h->items = grown;
        h->capacity = bigger;
    }
    int i = h->count++;
    for (; i > 0 && h->items[(i - 1) / 2].cost > o.cost; i = (i - 1) / 2) h->items[i] = h->items[(i - 1) / 2];
    h->items[i] = o;
    return true;
}

static Open heap_pop(Heap* h) {
    const Open top = h->items[0], last = h->items[--h->count];
    int i = 0;
    for (;;) {
        int child = i * 2 + 1;
        if (child >= h->count) break;
        if (child + 1 < h->count && h->items[child + 1].cost < h->items[child].cost) child++;
        if (h->items[child].cost >= last.cost) break;
        h->items[i] = h->items[child];
        i = child;
    }
    h->items[i] = last;
    return top;
}

static float step_cost(const OPXTilemap* map, OPXTileCoord a, OPXTileCoord b, OPXStepCostFn cost, void* data) {
    if (!opx_tilemap_in_bounds(map, b.x, b.y)) return -1;
    if (cost) return cost(map, a, b, data);
    return opx_tilemap_can_step(map, a, b, 1) ? 1.0f : -1.0f;
}

bool opx_reach(OPXReach* r, const OPXTilemap* map, OPXTileCoord start, float budget, bool diagonal, OPXStepCostFn cost, void* data) {
    static const int WAYS[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
    memset(r, 0, sizeof(*r));
    if (!opx_tilemap_in_bounds(map, start.x, start.y)) return false;
    const size_t tiles = (size_t)map->width * (size_t)map->height;
    r->cost = malloc(tiles * sizeof(float));
    r->from = malloc(tiles * sizeof(int));
    if (!r->cost || !r->from) { opx_reach_free(r); return false; }
    r->width  = map->width;
    r->height = map->height;
    for (size_t i = 0; i < tiles; i++) { r->cost[i] = -1; r->from[i] = -1; }

    Heap open = {0};
    bool ok = true;
    r->cost[start.y * map->width + start.x] = 0;
    ok = heap_push(&open, (Open){0, start.y * map->width + start.x});
    while (ok && open.count > 0) {
        const Open o = heap_pop(&open);
        if (o.cost > r->cost[o.tile]) continue;   // a better way was found since
        const OPXTileCoord a = {o.tile % map->width, o.tile / map->width};
        for (int w = 0; ok && w < (diagonal ? 8 : 4); w++) {
            const OPXTileCoord b = {a.x + WAYS[w][0], a.y + WAYS[w][1]};
            float c = step_cost(map, a, b, cost, data);
            if (c < 0) continue;
            if (w >= 4) {   // not through the corner of a wall
                if (step_cost(map, a, (OPXTileCoord){b.x, a.y}, cost, data) < 0 || step_cost(map, a, (OPXTileCoord){a.x, b.y}, cost, data) < 0) continue;
                c *= 1.41421356f;
            }
            const float total = o.cost + c;
            const int tile = b.y * map->width + b.x;
            if (total > budget + 1e-4f || (r->cost[tile] >= 0 && r->cost[tile] <= total)) continue;
            r->cost[tile] = total;
            r->from[tile] = o.tile;
            ok = heap_push(&open, (Open){total, tile});
        }
    }
    free(open.items);
    if (!ok) opx_reach_free(r);
    return ok;
}

void opx_reach_free(OPXReach* r) {
    free(r->cost);
    free(r->from);
    memset(r, 0, sizeof(*r));
}

float opx_reach_cost(const OPXReach* r, OPXTileCoord to) {
    return to.x >= 0 && to.y >= 0 && to.x < r->width && to.y < r->height ? r->cost[to.y * r->width + to.x] : -1.0f;
}

int opx_reach_path(const OPXReach* r, OPXTileCoord to, OPXTileCoord* out, int most) {
    if (opx_reach_cost(r, to) < 0) return 0;
    int n = 0;
    for (int t = to.y * r->width + to.x; t >= 0; t = r->from[t]) n++;
    if (n > most) return -1;
    int i = n;
    for (int t = to.y * r->width + to.x; t >= 0; t = r->from[t]) out[--i] = (OPXTileCoord){t % r->width, t / r->width};
    return n;
}

// ── Undo ──────────────────────────────────────────────────────────────────────
// steps[0 .. at) is the past, newest last; steps[at .. count) is what was taken back, nearest first

typedef struct OPXUndoStep_ { void* data; size_t size; } Step;

static bool keep(Step* s, const void* data, size_t size) {
    s->data = malloc(size ? size : 1);
    s->size = size;
    if (s->data) memcpy(s->data, data, size);
    return s->data != NULL;
}

bool opx_undo_push(OPXUndo* u, const void* data, size_t size) {
    Step fresh;
    if (!keep(&fresh, data, size)) return false;
    while (u->count > u->at) free(u->steps[--u->count].data);   // a new move: nothing to do over
    const int most = u->most > 0 ? u->most : 100;
    while (u->count >= most) {
        free(u->steps[0].data);
        memmove(u->steps, u->steps + 1, sizeof(Step) * (size_t)--u->count);
    }
    if (u->count == u->capacity) {
        const int bigger = u->capacity ? u->capacity * 2 : 16;
        Step* grown = realloc(u->steps, sizeof(Step) * (size_t)bigger);
        if (!grown) { free(fresh.data); return false; }
        u->steps = grown;
        u->capacity = bigger;
    }
    u->steps[u->count++] = fresh;
    u->at = u->count;
    return true;
}

// The step and the game change places, so the same step works in both directions
static bool swap(Step* s, void* data, size_t size) {
    if (s->size != size) return false;
    unsigned char* a = s->data;
    unsigned char* b = data;
    for (size_t i = 0; i < size; i++) { const unsigned char c = a[i]; a[i] = b[i]; b[i] = c; }
    return true;
}

bool opx_undo_back(OPXUndo* u, void* data, size_t size) {
    if (u->at == 0 || !swap(&u->steps[u->at - 1], data, size)) return false;
    u->at--;
    return true;
}

bool opx_undo_again(OPXUndo* u, void* data, size_t size) {
    if (u->at == u->count || !swap(&u->steps[u->at], data, size)) return false;
    u->at++;
    return true;
}

void opx_undo_clear(OPXUndo* u) {
    for (int i = 0; i < u->count; i++) free(u->steps[i].data);
    free(u->steps);
    const int most = u->most;
    memset(u, 0, sizeof(*u));
    u->most = most;
}
