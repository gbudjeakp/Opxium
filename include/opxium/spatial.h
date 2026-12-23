#ifndef OPXIUM_SPATIAL_H
#define OPXIUM_SPATIAL_H

#include "math.h"
#include <stdbool.h>
#include <stdint.h>

// Finding what is near something without looking at everything: put each thing's box in the grid,
// then ask what is in an area. With thousands of enemies, bullets or trees this is far faster than
// testing every pair. Fill it again each frame for things that move.
//
//   OPXGrid grid = {0};
//   opx_grid_init(&grid, 64);                   // cells about the size of a thing or a bit bigger
//   opx_grid_clear(&grid);
//   for (int i = 0; i < count; i++) opx_grid_add(&grid, i, enemies[i].box);
//   int near[64];
//   int n = opx_grid_query_circle(&grid, hero.position, 100, near, 64);
//   ...
//   opx_grid_free(&grid);

typedef struct {
    float     cellSize;
    struct OPXGridEntry_* entries;   // what was added
    int       entryCount, entryCapacity;
    struct OPXGridNode_*  nodes;     // an entry in one cell
    int       nodeCount, nodeCapacity;
    int*      buckets;               // first node of each cell, by a hash of the cell
    int       bucketCount;
    uint32_t  query;                 // so each thing is given once however many cells it spans
} OPXGrid;

void opx_grid_init(OPXGrid* grid, float cellSize);
void opx_grid_clear(OPXGrid* grid);       // empty again, keeping its memory
void opx_grid_free(OPXGrid* grid);
// id is yours: an index into your array, an entity
void opx_grid_add(OPXGrid* grid, int id, OPXRect box);
void opx_grid_add_point(OPXGrid* grid, int id, Vec2 point);
int  opx_grid_count(const OPXGrid* grid);

// The ids of things whose boxes touch the area, each once, in no special order. Gives how many
// there are; only the first `capacity` are written.
int  opx_grid_query(OPXGrid* grid, OPXRect area, int* out, int capacity);
// Those whose boxes come within `radius` of `center`
int  opx_grid_query_circle(OPXGrid* grid, Vec2 center, float radius, int* out, int capacity);
// The thing nearest to `point` within `radius` (by the middle of its box), or -1; `except` is left
// out (pass -1 to leave out nothing), so a thing can find its nearest neighbour
int  opx_grid_nearest(OPXGrid* grid, Vec2 point, float radius, int except);

#endif
