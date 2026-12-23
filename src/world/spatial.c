#include "opxium/spatial.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct OPXGridEntry_ {
    int      id;
    OPXRect  box;
    uint32_t seen;   // the query that last gave it
};

struct OPXGridNode_ {
    int cx, cy;
    int entry;
    int next;
};

#define MAX_CELLS_PER_THING 64   // a box bigger than this many cells is put in the cells around it only

void opx_grid_init(OPXGrid* grid, float cellSize) {
    memset(grid, 0, sizeof(*grid));
    grid->cellSize = cellSize > 0.0f ? cellSize : 64.0f;
}

void opx_grid_free(OPXGrid* grid) {
    free(grid->entries);
    free(grid->nodes);
    free(grid->buckets);
    float size = grid->cellSize;
    memset(grid, 0, sizeof(*grid));
    grid->cellSize = size;
}

void opx_grid_clear(OPXGrid* grid) {
    grid->entryCount = 0;
    grid->nodeCount = 0;
    if (grid->buckets) memset(grid->buckets, 0xFF, sizeof(int) * (size_t)grid->bucketCount);   // all -1
}

int opx_grid_count(const OPXGrid* grid) { return grid->entryCount; }

static uint32_t bucket_of(const OPXGrid* g, int cx, int cy) {
    uint32_t h = (uint32_t)cx * 73856093u ^ (uint32_t)cy * 19349663u;
    return h & (uint32_t)(g->bucketCount - 1);
}

// More buckets as more is put in, so the lists stay short
static bool grow_buckets(OPXGrid* g, int nodes) {
    if (g->bucketCount >= nodes && g->bucketCount > 0) return true;
    int count = g->bucketCount ? g->bucketCount : 256;
    while (count < nodes) count *= 2;
    int* buckets = malloc(sizeof(int) * (size_t)count);
    if (!buckets) return g->bucketCount > 0;
    memset(buckets, 0xFF, sizeof(int) * (size_t)count);
    free(g->buckets);
    g->buckets = buckets;
    g->bucketCount = count;
    for (int i = 0; i < g->nodeCount; i++) {   // put the nodes back in their new buckets
        uint32_t b = bucket_of(g, g->nodes[i].cx, g->nodes[i].cy);
        g->nodes[i].next = g->buckets[b];
        g->buckets[b] = i;
    }
    return true;
}

static void cell_range(const OPXGrid* g, OPXRect r, int* x0, int* y0, int* x1, int* y1) {
    *x0 = (int)floorf(r.x / g->cellSize);
    *y0 = (int)floorf(r.y / g->cellSize);
    *x1 = (int)floorf((r.x + fmaxf(r.w, 0.0f)) / g->cellSize);
    *y1 = (int)floorf((r.y + fmaxf(r.h, 0.0f)) / g->cellSize);
}

void opx_grid_add(OPXGrid* g, int id, OPXRect box) {
    if (g->cellSize <= 0.0f) g->cellSize = 64.0f;
    if (g->entryCount == g->entryCapacity) {
        int bigger = g->entryCapacity ? g->entryCapacity * 2 : 256;
        struct OPXGridEntry_* grown = realloc(g->entries, sizeof(*grown) * (size_t)bigger);
        if (!grown) return;
        g->entries = grown;
        g->entryCapacity = bigger;
    }
    int entry = g->entryCount++;
    g->entries[entry] = (struct OPXGridEntry_){id, box, g->query};

    int x0, y0, x1, y1;
    cell_range(g, box, &x0, &y0, &x1, &y1);
    if ((x1 - x0 + 1) * (y1 - y0 + 1) > MAX_CELLS_PER_THING) {   // huge: only round its middle
        int mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
        x0 = mx - 3; x1 = mx + 4; y0 = my - 3; y1 = my + 4;
    }
    int needed = g->nodeCount + (x1 - x0 + 1) * (y1 - y0 + 1);
    if (needed > g->nodeCapacity) {
        int bigger = g->nodeCapacity ? g->nodeCapacity : 512;
        while (bigger < needed) bigger *= 2;
        struct OPXGridNode_* grown = realloc(g->nodes, sizeof(*grown) * (size_t)bigger);
        if (!grown) return;
        g->nodes = grown;
        g->nodeCapacity = bigger;
    }
    if (!grow_buckets(g, needed)) return;
    for (int cy = y0; cy <= y1; cy++)
        for (int cx = x0; cx <= x1; cx++) {
            uint32_t b = bucket_of(g, cx, cy);
            g->nodes[g->nodeCount] = (struct OPXGridNode_){cx, cy, entry, g->buckets[b]};
            g->buckets[b] = g->nodeCount++;
        }
}

void opx_grid_add_point(OPXGrid* g, int id, Vec2 point) { opx_grid_add(g, id, (OPXRect){point.x, point.y, 0, 0}); }

static bool touches(OPXRect a, OPXRect b) {
    return a.x <= b.x + b.w && b.x <= a.x + a.w && a.y <= b.y + b.h && b.y <= a.y + a.h;
}

static float distance_to_box(Vec2 p, OPXRect b) {
    float dx = fmaxf(fmaxf(b.x - p.x, 0.0f), p.x - (b.x + b.w));
    float dy = fmaxf(fmaxf(b.y - p.y, 0.0f), p.y - (b.y + b.h));
    return sqrtf(dx * dx + dy * dy);
}

// Calls back for each thing in the cells the area covers, once each
typedef bool (*Visit)(const struct OPXGridEntry_* e, void* context);

static void visit(OPXGrid* g, OPXRect area, Visit fn, void* context) {
    if (g->bucketCount == 0 || g->entryCount == 0) return;
    g->query++;
    if (g->query == 0) {   // wrapped round: start the marks again
        for (int i = 0; i < g->entryCount; i++) g->entries[i].seen = 0;
        g->query = 1;
    }
    int x0, y0, x1, y1;
    cell_range(g, area, &x0, &y0, &x1, &y1);
    for (int cy = y0; cy <= y1; cy++)
        for (int cx = x0; cx <= x1; cx++)
            for (int n = g->buckets[bucket_of(g, cx, cy)]; n >= 0; n = g->nodes[n].next) {
                const struct OPXGridNode_* node = &g->nodes[n];
                if (node->cx != cx || node->cy != cy) continue;
                struct OPXGridEntry_* e = &g->entries[node->entry];
                if (e->seen == g->query) continue;
                e->seen = g->query;
                if (!fn(e, context)) return;
            }
}

typedef struct {
    OPXRect area;
    Vec2    center;
    float   radius;
    bool    circle;
    int*    out;
    int     capacity, count;
} Gather;

static bool gather(const struct OPXGridEntry_* e, void* context) {
    Gather* g = context;
    bool in = g->circle ? distance_to_box(g->center, e->box) <= g->radius : touches(g->area, e->box);
    if (in) {
        if (g->count < g->capacity) g->out[g->count] = e->id;
        g->count++;
    }
    return true;
}

int opx_grid_query(OPXGrid* grid, OPXRect area, int* out, int capacity) {
    Gather g = {.area = area, .out = out, .capacity = out ? capacity : 0};
    visit(grid, area, gather, &g);
    return g.count;
}

int opx_grid_query_circle(OPXGrid* grid, Vec2 center, float radius, int* out, int capacity) {
    Gather g = {.center = center, .radius = radius, .circle = true, .out = out, .capacity = out ? capacity : 0};
    visit(grid, (OPXRect){center.x - radius, center.y - radius, radius * 2, radius * 2}, gather, &g);
    return g.count;
}

typedef struct {
    Vec2  point;
    float best;
    int   found, except;
} Nearest;

static bool nearest(const struct OPXGridEntry_* e, void* context) {
    Nearest* n = context;
    if (e->id == n->except) return true;
    float dx = e->box.x + e->box.w * 0.5f - n->point.x, dy = e->box.y + e->box.h * 0.5f - n->point.y;
    float d = sqrtf(dx * dx + dy * dy);
    if (d <= n->best) { n->best = d; n->found = e->id; }
    return true;
}

int opx_grid_nearest(OPXGrid* grid, Vec2 point, float radius, int except) {
    Nearest n = {point, radius, -1, except};
    visit(grid, (OPXRect){point.x - radius, point.y - radius, radius * 2, radius * 2}, nearest, &n);
    return n.found;
}
