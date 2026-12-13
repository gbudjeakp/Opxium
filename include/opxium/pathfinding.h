#ifndef OPXIUM_PATHFINDING_H
#define OPXIUM_PATHFINDING_H

#include "tilemap.h"

typedef struct {
    bool  allowDiagonal; // 8-way movement; corners are never cut through blocked tiles
    float maxStep;       // largest allowed height difference between adjacent tiles
    float heightCost;    // extra cost per level of height change (prefers flat routes)
    bool  jumpPoints;    // use jump-point search: same route length, much faster on big open maps.
                         // It needs diagonals and a map whose walkable tiles are all the same
                         // height; otherwise it is ignored and plain A* runs.
} OPXPathOptions;

// Diagonals on, maxStep 1 level, heightCost 0.5, jumpPoints off
OPXPathOptions opx_path_default_options(void);

// A* over the tilemap. Writes the route from `start` to `goal` (both included) into `outPath`.
// Returns the number of tiles, 0 if there is no route (or start/goal is invalid or blocked),
// or -1 if the route does not fit in `capacity`. `options` may be NULL for the defaults.
int opx_path_find(const OPXTilemap* map, OPXTileCoord start, OPXTileCoord goal,
                  const OPXPathOptions* options, OPXTileCoord* outPath, int capacity);

// ── Smoothing ─────────────────────────────────────────────────────────────────

// Removes the waypoints a character does not need, so it walks in straight lines at any angle
// instead of zigzagging along the grid. Edits `path` in place and returns the new length; walk
// straight from each remaining tile centre to the next.
//
// `agentRadius` is half the character's width in tiles (0 to 0.5): straight lines keep that far
// from walls. Use the same `options` as the search, so height limits still hold and a line never
// costs more than the route it replaces.
int opx_path_smooth(const OPXTilemap* map, const OPXPathOptions* options, float agentRadius,
                    OPXTileCoord* path, int count);

// ── Request queue ─────────────────────────────────────────────────────────────
// Spreads searches over several frames so many units asking at once do not cause a hitch.
//
//   opx_path_queue_init(&queue, 2000);                         // tiles examined per update
//   ticket = opx_path_request(&queue, &map, from, to, NULL);
//   // every update:
//   opx_path_queue_update(&queue);
//   if (ticket && opx_path_poll(&queue, ticket, path, 256, &count) != OPX_PATH_PENDING) ticket = 0;

#define OPX_PATH_QUEUE_MAX 64

typedef enum {
    OPX_PATH_PENDING,   // still waiting or searching; ask again next update
    OPX_PATH_FOUND,     // the route was copied out; the ticket is finished
    OPX_PATH_NO_ROUTE,  // there is no way there; the ticket is finished
    OPX_PATH_TOO_LONG,  // `capacity` is too small: *count is the length needed. Ask again with a
                        // bigger buffer, or cancel the ticket
    OPX_PATH_INVALID,   // not a live ticket (already finished or cancelled)
} OPXPathStatus;

typedef uint32_t OPXPathTicket;   // 0 is never a valid ticket

typedef struct {
    struct {
        OPXPathTicket     ticket;  // 0 when the slot is free
        uint32_t          order;   // older requests are served first
        const OPXTilemap* map;
        OPXTileCoord      start, goal;
        OPXPathOptions    options;
        OPXPathStatus     status;
        OPXTileCoord*     path;
        int               count;
    } requests[OPX_PATH_QUEUE_MAX];
    struct OPXPathSearch* search;  // the request being worked on, or NULL
    int      active;               // its slot
    int      nodesPerUpdate;
    uint32_t counter;
} OPXPathQueue;

// `nodesPerUpdate` is how many tiles one opx_path_queue_update may examine (at least 1)
void opx_path_queue_init(OPXPathQueue* queue, int nodesPerUpdate);
void opx_path_queue_destroy(OPXPathQueue* queue);

// Asks for a route. Returns 0 if the queue is full. The map must stay alive, and keep its size,
// until the ticket is finished or cancelled. If tiles change meanwhile the route may be out of date.
OPXPathTicket opx_path_request(OPXPathQueue* queue, const OPXTilemap* map, OPXTileCoord start,
                               OPXTileCoord goal, const OPXPathOptions* options);

// Does one slice of work
void opx_path_queue_update(OPXPathQueue* queue);

// Asks how a request is doing, and collects its route once it is found
OPXPathStatus opx_path_poll(OPXPathQueue* queue, OPXPathTicket ticket, OPXTileCoord* outPath,
                            int capacity, int* count);

// Forgets a request, for example because the unit died
void opx_path_cancel(OPXPathQueue* queue, OPXPathTicket ticket);

#endif // OPXIUM_PATHFINDING_H
