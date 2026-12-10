#ifndef OPXIUM_PATHFINDING_H
#define OPXIUM_PATHFINDING_H

#include "tilemap.h"

typedef struct {
    bool  allowDiagonal; // 8-way movement; corners are never cut through blocked tiles
    float maxStep;       // largest allowed height difference between adjacent tiles
    float heightCost;    // extra cost per level of height change (prefers flat routes)
} OPXPathOptions;

// Diagonals on, maxStep 1 level, heightCost 0.5
OPXPathOptions opx_path_default_options(void);

// A* over the tilemap. Writes the route from `start` to `goal` (both included) into `outPath`.
// Returns the number of tiles, 0 if there is no route (or start/goal is invalid or blocked),
// or -1 if the route does not fit in `capacity`. `options` may be NULL for the defaults.
int opx_path_find(const OPXTilemap* map, OPXTileCoord start, OPXTileCoord goal,
                  const OPXPathOptions* options, OPXTileCoord* outPath, int capacity);

#endif // OPXIUM_PATHFINDING_H
