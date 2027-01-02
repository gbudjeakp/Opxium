#include "opxium/flow.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// Dijkstra's search outwards from the goals. Every tile remembers the neighbour it was reached
// from, which is the way to go.

typedef struct { float cost; int tile; } Entry;

static const int DX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
static const int DY[8] = {0, 0, 1, -1, 1, -1, 1, -1};
static const int BACK[8] = {1, 0, 3, 2, 7, 6, 5, 4};   // the same step the other way

static void push(Entry* heap, int* count, Entry e) {
    int i = (*count)++;
    while (i > 0 && heap[(i - 1) / 2].cost > e.cost) { heap[i] = heap[(i - 1) / 2]; i = (i - 1) / 2; }
    heap[i] = e;
}

static Entry pop(Entry* heap, int* count) {
    const Entry top = heap[0], last = heap[--(*count)];
    int i = 0;
    for (;;) {
        int child = i * 2 + 1;
        if (child >= *count) break;
        if (child + 1 < *count && heap[child + 1].cost < heap[child].cost) child++;
        if (heap[child].cost >= last.cost) break;
        heap[i] = heap[child];
        i = child;
    }
    heap[i] = last;
    return top;
}

void opx_flow_free(OPXFlow* f) {
    free(f->cost);
    free(f->way);
    free(f->heap);
    memset(f, 0, sizeof(*f));
}

bool opx_flow_build(OPXFlow* f, const OPXTilemap* map, const OPXTileCoord* goals, int goalCount, const OPXPathOptions* options) {
    const OPXPathOptions o = options ? *options : opx_path_default_options();
    const size_t tiles = (size_t)map->width * (size_t)map->height;
    if (f->width != map->width || f->height != map->height || !f->cost) {
        opx_flow_free(f);
        f->cost = malloc(sizeof(float) * tiles);
        f->way  = malloc(tiles);
        f->heap = malloc(sizeof(Entry) * tiles * 9);   // a tile is put in at most once for each neighbour, and as a goal
        if (!f->cost || !f->way || !f->heap) { opx_flow_free(f); return false; }
        f->width  = map->width;
        f->height = map->height;
    }
    for (size_t i = 0; i < tiles; i++) { f->cost[i] = -1.0f; f->way[i] = -1; }

    Entry* heap = f->heap;
    int count = 0;
    for (int i = 0; i < goalCount; i++) {
        if (opx_tilemap_is_blocked(map, goals[i].x, goals[i].y)) continue;   // outside counts as blocked
        const int t = goals[i].y * map->width + goals[i].x;
        if (f->cost[t] == 0.0f) continue;
        f->cost[t] = 0.0f;
        push(heap, &count, (Entry){0.0f, t});
    }
    if (count == 0) return false;

    while (count > 0) {
        const Entry e = pop(heap, &count);
        if (e.cost > f->cost[e.tile]) continue;   // found a shorter way since
        const OPXTileCoord to = {e.tile % map->width, e.tile / map->width};
        for (int d = 0; d < (o.allowDiagonal ? 8 : 4); d++) {
            const OPXTileCoord from = {to.x + DX[d], to.y + DY[d]};
            if (opx_tilemap_is_blocked(map, from.x, from.y) || !opx_tilemap_can_step(map, from, to, o.maxStep)) continue;
            if (d >= 4) {   // never across a corner: both tiles beside the step must be walkable
                const OPXTileCoord a = {to.x, from.y}, b = {from.x, to.y};
                if (!opx_tilemap_can_step(map, from, a, o.maxStep) || !opx_tilemap_can_step(map, a, to, o.maxStep) ||
                    !opx_tilemap_can_step(map, from, b, o.maxStep) || !opx_tilemap_can_step(map, b, to, o.maxStep)) continue;
            }
            const int t = from.y * map->width + from.x;
            const float climb = fabsf((float)map->tiles[t].height - (float)map->tiles[e.tile].height);
            const float cost = e.cost + (d >= 4 ? 1.41421356f : 1.0f) + climb * o.heightCost;
            if (f->cost[t] >= 0.0f && cost >= f->cost[t]) continue;
            f->cost[t] = cost;
            f->way[t]  = (int8_t)BACK[d];
            push(heap, &count, (Entry){cost, t});
        }
    }
    return true;
}

static bool inside(const OPXFlow* f, OPXTileCoord t) {
    return f->cost && t.x >= 0 && t.y >= 0 && t.x < f->width && t.y < f->height;
}

Vec2 opx_flow_direction(const OPXFlow* f, const OPXTilemap* map, Vec2 position) {
    OPXTileCoord t = opx_tilemap_world_to_tile(map, position);
    if (!inside(f, t)) return vec2_zero();
    const int way = f->way[t.y * f->width + t.x];
    if (way < 0) return vec2_zero();
    t.x += DX[way];
    t.y += DY[way];
    return vec2_norm(vec2_sub(opx_tilemap_tile_center(map, t), position));
}

float opx_flow_distance(const OPXFlow* f, OPXTileCoord t) {
    return inside(f, t) ? f->cost[t.y * f->width + t.x] : -1.0f;
}
