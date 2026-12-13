#include "opxium/pathfinding.h"
#include <limits.h>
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
    return (OPXPathOptions){.allowDiagonal = true, .maxStep = 1.0f, .heightCost = 0.5f, .jumpPoints = false};
}

static float heuristic(OPXTileCoord a, OPXTileCoord b, bool diagonal) {
    float dx = (float)abs(a.x - b.x), dy = (float)abs(a.y - b.y);
    if (!diagonal) return dx + dy;
    return (dx + dy) + (SQRT2 - 2.0f) * fminf(dx, dy); // octile distance
}

// ── The search ────────────────────────────────────────────────────────────────
// Kept in a struct so it can stop after some number of tiles and carry on later (see the queue)

struct OPXPathSearch {
    const OPXTilemap* map;
    OPXTileCoord   goal;
    OPXPathOptions opt;
    bool           jumpPoints;
    int            goalNode;
    float*         cost;
    int*           parent;
    unsigned char* closed;
    Heap           heap;
};
typedef struct OPXPathSearch Search;

typedef enum { SEARCH_RUNNING, SEARCH_FOUND, SEARCH_FAILED } SearchState;

// Jump-point search skips over tiles, which is only right when every step costs the same
static bool map_is_level(const OPXTilemap* map) {
    int level = -1;
    for (size_t i = 0; i < (size_t)map->width * (size_t)map->height; i++) {
        if (map->tiles[i].flags & OPX_TILE_BLOCKED) continue;
        if (level < 0) level = map->tiles[i].height;
        else if (level != map->tiles[i].height) return false;
    }
    return true;
}

static void search_free(Search* s) {
    free(s->cost);
    free(s->parent);
    free(s->closed);
    free(s->heap.items);
    memset(s, 0, sizeof(*s));
}

// False if there is nothing to search: bad start or goal, or out of memory
static bool search_begin(Search* s, const OPXTilemap* map, OPXTileCoord start, OPXTileCoord goal,
                         const OPXPathOptions* opt) {
    memset(s, 0, sizeof(*s));
    if (opx_tilemap_is_blocked(map, start.x, start.y) || opx_tilemap_is_blocked(map, goal.x, goal.y))
        return false;   // also covers tiles outside the map

    s->map        = map;
    s->goal       = goal;
    s->opt        = *opt;
    s->goalNode   = goal.y * map->width + goal.x;
    s->jumpPoints = opt->jumpPoints && opt->allowDiagonal && map_is_level(map);

    const size_t nodeCount = (size_t)map->width * (size_t)map->height;
    s->cost   = malloc(nodeCount * sizeof(float));
    s->parent = malloc(nodeCount * sizeof(int));
    s->closed = calloc(nodeCount, 1);
    if (!s->cost || !s->parent || !s->closed) { search_free(s); return false; }
    for (size_t i = 0; i < nodeCount; i++) { s->cost[i] = INFINITY; s->parent[i] = -1; }

    int startNode = start.y * map->width + start.x;
    s->cost[startNode] = 0.0f;
    if (!heap_push(&s->heap, heuristic(start, goal, opt->allowDiagonal), startNode)) { search_free(s); return false; }
    return true;
}

// Records a cheaper way to reach `next`. False only when out of memory.
static bool relax(Search* s, int from, OPXTileCoord next, float newCost) {
    int node = next.y * s->map->width + next.x;
    if (s->closed[node] || newCost >= s->cost[node]) return true;
    s->cost[node]   = newCost;
    s->parent[node] = from;
    return heap_push(&s->heap, newCost + heuristic(next, s->goal, s->opt.allowDiagonal), node);
}

static const int DX[8] = {1, -1, 0, 0, 1, 1, -1, -1};
static const int DY[8] = {0, 0, 1, -1, 1, -1, 1, -1};

static bool expand_astar(Search* s, int node, OPXTileCoord cur) {
    const OPXTilemap* map = s->map;
    const int dirCount = s->opt.allowDiagonal ? 8 : 4;
    for (int d = 0; d < dirCount; d++) {
        OPXTileCoord next = {cur.x + DX[d], cur.y + DY[d]};
        if (!opx_tilemap_can_step(map, cur, next, s->opt.maxStep)) continue;

        bool diagonal = DX[d] != 0 && DY[d] != 0;
        if (diagonal) {
            // No cutting corners: both orthogonal neighbours must be walkable too
            OPXTileCoord sideA = {cur.x + DX[d], cur.y};
            OPXTileCoord sideB = {cur.x, cur.y + DY[d]};
            if (!opx_tilemap_can_step(map, cur, sideA, s->opt.maxStep) ||
                !opx_tilemap_can_step(map, cur, sideB, s->opt.maxStep))
                continue;
        }

        float climb = fabsf((float)opx_tilemap_at(map, next.x, next.y)->height -
                            (float)opx_tilemap_at(map, cur.x, cur.y)->height);
        if (!relax(s, node, next, s->cost[node] + (diagonal ? SQRT2 : 1.0f) + s->opt.heightCost * climb))
            return false;
    }
    return true;
}

static bool open_at(const Search* s, int x, int y) { return !opx_tilemap_is_blocked(s->map, x, y); }

// Walks in a straight line until something interesting: the goal, or a gap opening beside us
static bool jump_straight(const Search* s, int x, int y, int dx, int dy, OPXTileCoord* out) {
    for (; open_at(s, x, y); x += dx, y += dy) {
        bool stop = (x == s->goal.x && y == s->goal.y);
        if (dx != 0)
            stop = stop || (open_at(s, x, y - 1) && !open_at(s, x - dx, y - 1)) ||
                           (open_at(s, x, y + 1) && !open_at(s, x - dx, y + 1));
        else
            stop = stop || (open_at(s, x - 1, y) && !open_at(s, x - 1, y - dy)) ||
                           (open_at(s, x + 1, y) && !open_at(s, x + 1, y - dy));
        if (stop) { *out = (OPXTileCoord){x, y}; return true; }
    }
    return false;
}

// (x, y) is the first tile to consider when moving by (dx, dy)
static bool jump(const Search* s, int x, int y, int dx, int dy, OPXTileCoord* out) {
    if (dx == 0 || dy == 0) return jump_straight(s, x, y, dx, dy, out);
    OPXTileCoord ignored;
    while (open_at(s, x, y)) {
        if ((x == s->goal.x && y == s->goal.y) || jump_straight(s, x + dx, y, dx, 0, &ignored) ||
            jump_straight(s, x, y + dy, 0, dy, &ignored)) {
            *out = (OPXTileCoord){x, y};
            return true;
        }
        if (!open_at(s, x + dx, y) || !open_at(s, x, y + dy)) return false;   // no cutting corners
        x += dx;
        y += dy;
    }
    return false;
}

static int sign_of(int v) { return (v > 0) - (v < 0); }

static bool expand_jump_points(Search* s, int node, OPXTileCoord cur) {
    int px = 0, py = 0;   // the direction we arrived in; (0, 0) at the start
    if (s->parent[node] >= 0) {
        px = sign_of(cur.x - s->parent[node] % s->map->width);
        py = sign_of(cur.y - s->parent[node] / s->map->width);
    }
    for (int d = 0; d < 8; d++) {
        int dx = DX[d], dy = DY[d];
        // Skip directions the previous tile could have taken just as cheaply without us
        if (px != 0 && py != 0) {
            if ((dx != 0 && dx != px) || (dy != 0 && dy != py)) continue;
        } else if (px != 0) {
            if (dx == -px) continue;
        } else if (py != 0) {
            if (dy == -py) continue;
        }
        if (dx != 0 && dy != 0 && (!open_at(s, cur.x + dx, cur.y) || !open_at(s, cur.x, cur.y + dy))) continue;

        OPXTileCoord next;
        if (!jump(s, cur.x + dx, cur.y + dy, dx, dy, &next)) continue;
        if (!relax(s, node, next, s->cost[node] + heuristic(cur, next, true))) return false;
    }
    return true;
}

// Examines at most *budget tiles and takes off what it used
static SearchState search_run(Search* s, int* budget) {
    while (s->heap.count > 0) {
        if (*budget <= 0) return SEARCH_RUNNING;
        int node = heap_pop(&s->heap).node;
        if (s->closed[node]) continue; // stale heap entry
        (*budget)--;
        s->closed[node] = 1;
        if (node == s->goalNode) return SEARCH_FOUND;

        OPXTileCoord cur = {node % s->map->width, node / s->map->width};
        if (!(s->jumpPoints ? expand_jump_points(s, node, cur) : expand_astar(s, node, cur))) return SEARCH_FAILED;
    }
    return SEARCH_FAILED;
}

// Number of tiles on the route, counting the ones jump points skipped over
static int route_length(const Search* s) {
    const int w = s->map->width;
    int length = 1;
    for (int n = s->goalNode; s->parent[n] >= 0; n = s->parent[n]) {
        int dx = abs(n % w - s->parent[n] % w), dy = abs(n / w - s->parent[n] / w);
        length += dx > dy ? dx : dy;
    }
    return length;
}

static void route_copy(const Search* s, OPXTileCoord* out, int length) {
    const int w = s->map->width;
    int i = length - 1;
    OPXTileCoord c = s->goal;
    out[i--] = c;
    for (int n = s->goalNode; s->parent[n] >= 0; n = s->parent[n]) {
        OPXTileCoord p = {s->parent[n] % w, s->parent[n] / w};
        while (c.x != p.x || c.y != p.y) {
            c.x += sign_of(p.x - c.x);
            c.y += sign_of(p.y - c.y);
            out[i--] = c;
        }
    }
}

int opx_path_find(const OPXTilemap* map, OPXTileCoord start, OPXTileCoord goal,
                  const OPXPathOptions* options, OPXTileCoord* outPath, int capacity) {
    OPXPathOptions opt = options ? *options : opx_path_default_options();
    Search s;
    if (!search_begin(&s, map, start, goal, &opt)) return 0;

    int result = 0, budget = INT_MAX;
    if (search_run(&s, &budget) == SEARCH_FOUND) {
        result = route_length(&s);
        if (result > capacity) result = -1;
        else route_copy(&s, outPath, result);
    }
    search_free(&s);
    return result;
}

// ── Smoothing ─────────────────────────────────────────────────────────────────

// Walks every tile under the line from a to b (in tiles). Returns the cost of the walk, or a
// negative number if some step on the way is not allowed.
static float line_cost(const OPXTilemap* map, const OPXPathOptions* opt, double ax, double ay, double bx, double by) {
    int x = (int)floor(ax), y = (int)floor(ay);
    const int gx = (int)floor(bx), gy = (int)floor(by);
    const double dx = bx - ax, dy = by - ay;
    const int sx = (dx > 0) - (dx < 0), sy = (dy > 0) - (dy < 0);
    float climb = 0.0f;

    for (int guard = abs(gx - x) + abs(gy - y); (x != gx || y != gy) && guard >= 0; guard--) {
        double tx = x != gx ? ((double)(x + (sx > 0)) - ax) / dx : INFINITY;
        double ty = y != gy ? ((double)(y + (sy > 0)) - ay) / dy : INFINITY;
        OPXTileCoord from = {x, y}, to = from;
        if (fabs(tx - ty) < 1e-9) {
            // Through a corner, like a diagonal step: both sides must be walkable
            if (!opx_tilemap_can_step(map, from, (OPXTileCoord){x + sx, y}, opt->maxStep) ||
                !opx_tilemap_can_step(map, from, (OPXTileCoord){x, y + sy}, opt->maxStep))
                return -1.0f;
            to.x += sx;
            to.y += sy;
        } else if (tx < ty) {
            to.x += sx;
        } else {
            to.y += sy;
        }
        if (!opx_tilemap_can_step(map, from, to, opt->maxStep)) return -1.0f;
        climb += fabsf((float)opx_tilemap_at(map, to.x, to.y)->height - (float)opx_tilemap_at(map, x, y)->height);
        x = to.x;
        y = to.y;
    }
    return (float)sqrt(dx * dx + dy * dy) + opt->heightCost * climb;
}

// Can a box of half size `radius` go straight from one tile centre to another for at most maxCost?
static bool can_walk_straight(const OPXTilemap* map, const OPXPathOptions* opt, float radius,
                              OPXTileCoord a, OPXTileCoord b, float maxCost) {
    double ax = a.x + 0.5, ay = a.y + 0.5, bx = b.x + 0.5, by = b.y + 0.5;
    float cost = line_cost(map, opt, ax, ay, bx, by);
    if (cost < 0.0f || cost > maxCost + 0.001f) return false;
    if (radius <= 0.0f) return true;

    // The two corners of the box that stick out furthest to either side of the line. Nothing can
    // fit between them without touching one, because the box is no wider than a tile.
    double ox = radius, oy = ((b.x - a.x) >= 0) == ((b.y - a.y) >= 0) ? -radius : radius;
    return line_cost(map, opt, ax + ox, ay + oy, bx + ox, by + oy) >= 0.0f &&
           line_cost(map, opt, ax - ox, ay - oy, bx - ox, by - oy) >= 0.0f;
}

int opx_path_smooth(const OPXTilemap* map, const OPXPathOptions* options, float agentRadius,
                    OPXTileCoord* path, int count) {
    if (count <= 2) return count;
    OPXPathOptions opt = options ? *options : opx_path_default_options();
    float radius = agentRadius < 0.0f ? 0.0f : (agentRadius > 0.49f ? 0.49f : agentRadius);

    // Stretch a line from the last kept waypoint for as long as it stays clear
    int kept = 1;                    // path[0 .. kept) is final
    OPXTileCoord anchor = path[0];
    OPXTileCoord previous = path[1];
    float walked = line_cost(map, &opt, anchor.x + 0.5, anchor.y + 0.5, previous.x + 0.5, previous.y + 0.5);
    for (int i = 2; i < count; i++) {
        OPXTileCoord cur = path[i];
        float step = line_cost(map, &opt, previous.x + 0.5, previous.y + 0.5, cur.x + 0.5, cur.y + 0.5);
        if (can_walk_straight(map, &opt, radius, anchor, cur, walked + step)) {
            walked += step;
        } else {
            path[kept++] = previous;
            anchor = previous;
            walked = step;
        }
        previous = cur;
    }
    path[kept++] = previous;
    return kept;
}

// ── Queue ─────────────────────────────────────────────────────────────────────

void opx_path_queue_init(OPXPathQueue* queue, int nodesPerUpdate) {
    memset(queue, 0, sizeof(*queue));
    queue->nodesPerUpdate = nodesPerUpdate < 1 ? 1 : nodesPerUpdate;
}

static void stop_search(OPXPathQueue* queue) {
    if (!queue->search) return;
    search_free(queue->search);
    free(queue->search);
    queue->search = NULL;
}

void opx_path_queue_destroy(OPXPathQueue* queue) {
    stop_search(queue);
    for (int i = 0; i < OPX_PATH_QUEUE_MAX; i++) free(queue->requests[i].path);
    memset(queue, 0, sizeof(*queue));
}

static int find_ticket(const OPXPathQueue* queue, OPXPathTicket ticket) {
    for (int i = 0; ticket && i < OPX_PATH_QUEUE_MAX; i++)
        if (queue->requests[i].ticket == ticket) return i;
    return -1;
}

OPXPathTicket opx_path_request(OPXPathQueue* queue, const OPXTilemap* map, OPXTileCoord start,
                               OPXTileCoord goal, const OPXPathOptions* options) {
    for (int i = 0; i < OPX_PATH_QUEUE_MAX; i++) {
        if (queue->requests[i].ticket) continue;
        if (++queue->counter == 0) queue->counter = 1;
        memset(&queue->requests[i], 0, sizeof(queue->requests[i]));
        queue->requests[i].ticket  = queue->counter;
        queue->requests[i].order   = queue->counter;
        queue->requests[i].map     = map;
        queue->requests[i].start   = start;
        queue->requests[i].goal    = goal;
        queue->requests[i].options = options ? *options : opx_path_default_options();
        return queue->requests[i].ticket;
    }
    return 0;
}

static int oldest_pending(const OPXPathQueue* queue) {
    int best = -1;
    for (int i = 0; i < OPX_PATH_QUEUE_MAX; i++) {
        if (!queue->requests[i].ticket || queue->requests[i].status != OPX_PATH_PENDING) continue;
        if (best < 0 || (int32_t)(queue->requests[i].order - queue->requests[best].order) < 0) best = i;
    }
    return best;
}

void opx_path_queue_update(OPXPathQueue* queue) {
    int budget = queue->nodesPerUpdate;
    while (budget > 0) {
        if (!queue->search) {
            int next = oldest_pending(queue);
            if (next < 0) return;
            queue->search = malloc(sizeof(Search));
            if (!queue->search) return;   // try again next update
            queue->active = next;
            if (!search_begin(queue->search, queue->requests[next].map, queue->requests[next].start,
                              queue->requests[next].goal, &queue->requests[next].options)) {
                queue->requests[next].status = OPX_PATH_NO_ROUTE;
                stop_search(queue);
                budget--;
                continue;
            }
        }

        SearchState state = search_run(queue->search, &budget);
        if (state == SEARCH_RUNNING) return;

        int slot = queue->active;
        queue->requests[slot].status = OPX_PATH_NO_ROUTE;
        if (state == SEARCH_FOUND) {
            int length = route_length(queue->search);
            queue->requests[slot].path = malloc((size_t)length * sizeof(OPXTileCoord));
            if (queue->requests[slot].path) {
                route_copy(queue->search, queue->requests[slot].path, length);
                queue->requests[slot].count  = length;
                queue->requests[slot].status = OPX_PATH_FOUND;
            }
        }
        stop_search(queue);
    }
}

static void free_slot(OPXPathQueue* queue, int slot) {
    if (queue->search && queue->active == slot) stop_search(queue);
    free(queue->requests[slot].path);
    memset(&queue->requests[slot], 0, sizeof(queue->requests[slot]));
}

OPXPathStatus opx_path_poll(OPXPathQueue* queue, OPXPathTicket ticket, OPXTileCoord* outPath,
                            int capacity, int* count) {
    if (count) *count = 0;
    int slot = find_ticket(queue, ticket);
    if (slot < 0) return OPX_PATH_INVALID;

    OPXPathStatus status = queue->requests[slot].status;
    if (status == OPX_PATH_PENDING) return status;
    if (status == OPX_PATH_FOUND) {
        if (count) *count = queue->requests[slot].count;
        if (queue->requests[slot].count > capacity) return OPX_PATH_TOO_LONG;
        memcpy(outPath, queue->requests[slot].path, (size_t)queue->requests[slot].count * sizeof(OPXTileCoord));
    }
    free_slot(queue, slot);
    return status;
}

void opx_path_cancel(OPXPathQueue* queue, OPXPathTicket ticket) {
    int slot = find_ticket(queue, ticket);
    if (slot >= 0) free_slot(queue, slot);
}
