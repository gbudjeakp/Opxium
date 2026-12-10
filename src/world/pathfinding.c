#include "opxium/pathfinding.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SQRT2 1.41421356f

typedef struct { float f; int node; } HeapEntry;

typedef struct {
    HeapEntry* items;
    size_t     count;
    size_t     capacity;
} Heap;

static bool heap_push(Heap* h, float f, int node) {
    if (h->count == h->capacity) {
        size_t cap = h->capacity ? h->capacity * 2 : 256;
        HeapEntry* grown = realloc(h->items, cap * sizeof(HeapEntry));
        if (!grown) return false;
        h->items = grown;
        h->capacity = cap;
    }
    size_t i = h->count++;
    h->items[i] = (HeapEntry){f, node};
    while (i > 0) {
        size_t parent = (i - 1) / 2;
        if (h->items[parent].f <= h->items[i].f) break;
        HeapEntry tmp = h->items[parent];
        h->items[parent] = h->items[i];
        h->items[i] = tmp;
        i = parent;
    }
    return true;
}

static HeapEntry heap_pop(Heap* h) {
    HeapEntry top = h->items[0];
    h->items[0] = h->items[--h->count];
    size_t i = 0;
    for (;;) {
        size_t l = 2 * i + 1, r = l + 1, smallest = i;
        if (l < h->count && h->items[l].f < h->items[smallest].f) smallest = l;
        if (r < h->count && h->items[r].f < h->items[smallest].f) smallest = r;
        if (smallest == i) break;
        HeapEntry tmp = h->items[smallest];
        h->items[smallest] = h->items[i];
        h->items[i] = tmp;
        i = smallest;
    }
    return top;
}

OPXPathOptions opx_path_default_options(void) {
    return (OPXPathOptions){.allowDiagonal = true, .maxStep = 1.0f, .heightCost = 0.5f};
}

static float heuristic(OPXTileCoord a, OPXTileCoord b, bool diagonal) {
    float dx = (float)abs(a.x - b.x), dy = (float)abs(a.y - b.y);
    if (!diagonal) return dx + dy;
    return (dx + dy) + (SQRT2 - 2.0f) * fminf(dx, dy); // octile distance
}

int opx_path_find(const OPXTilemap* map, OPXTileCoord start, OPXTileCoord goal,
                  const OPXPathOptions* options, OPXTileCoord* outPath, int capacity) {
    OPXPathOptions opt = options ? *options : opx_path_default_options();

    if (!opx_tilemap_in_bounds(map, start.x, start.y) || !opx_tilemap_in_bounds(map, goal.x, goal.y) ||
        opx_tilemap_is_blocked(map, start.x, start.y) || opx_tilemap_is_blocked(map, goal.x, goal.y))
        return 0;

    const int w = map->width;
    const size_t nodeCount = (size_t)w * (size_t)map->height;
    float* cost = malloc(nodeCount * sizeof(float));
    int* parent = malloc(nodeCount * sizeof(int));
    unsigned char* closed = calloc(nodeCount, 1);
    Heap heap = {0};

    int result = 0;
    if (!cost || !parent || !closed) goto done;
    for (size_t i = 0; i < nodeCount; i++) { cost[i] = INFINITY; parent[i] = -1; }

    int startNode = start.y * w + start.x;
    int goalNode  = goal.y * w + goal.x;
    cost[startNode] = 0.0f;
    if (!heap_push(&heap, heuristic(start, goal, opt.allowDiagonal), startNode)) goto done;

    static const int DX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
    static const int DY[8] = {0, 0, 1, -1, 1, -1, 1, -1};
    const int dirCount = opt.allowDiagonal ? 8 : 4;

    bool found = false;
    while (heap.count > 0) {
        HeapEntry entry = heap_pop(&heap);
        int node = entry.node;
        if (closed[node]) continue; // stale heap entry
        closed[node] = 1;
        if (node == goalNode) { found = true; break; }

        OPXTileCoord cur = {node % w, node / w};
        for (int d = 0; d < dirCount; d++) {
            OPXTileCoord next = {cur.x + DX[d], cur.y + DY[d]};
            if (!opx_tilemap_can_step(map, cur, next, opt.maxStep)) continue;

            bool diagonal = DX[d] != 0 && DY[d] != 0;
            if (diagonal) {
                // No cutting corners: both orthogonal neighbours must be walkable too
                OPXTileCoord sideA = {cur.x + DX[d], cur.y};
                OPXTileCoord sideB = {cur.x, cur.y + DY[d]};
                if (!opx_tilemap_can_step(map, cur, sideA, opt.maxStep) ||
                    !opx_tilemap_can_step(map, cur, sideB, opt.maxStep))
                    continue;
            }

            int nextNode = next.y * w + next.x;
            if (closed[nextNode]) continue;

            float climb = fabsf((float)opx_tilemap_at(map, next.x, next.y)->height -
                                (float)opx_tilemap_at(map, cur.x, cur.y)->height);
            float newCost = cost[node] + (diagonal ? SQRT2 : 1.0f) + opt.heightCost * climb;
            if (newCost < cost[nextNode]) {
                cost[nextNode] = newCost;
                parent[nextNode] = node;
                if (!heap_push(&heap, newCost + heuristic(next, goal, opt.allowDiagonal), nextNode))
                    goto done;
            }
        }
    }
    if (!found) goto done;

    int length = 0;
    for (int n = goalNode; n != -1; n = parent[n]) length++;
    if (length > capacity) { result = -1; goto done; }

    int i = length - 1;
    for (int n = goalNode; n != -1; n = parent[n]) outPath[i--] = (OPXTileCoord){n % w, n / w};
    result = length;

done:
    free(cost);
    free(parent);
    free(closed);
    free(heap.items);
    return result;
}
