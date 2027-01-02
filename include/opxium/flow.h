#ifndef OPXIUM_FLOW_H
#define OPXIUM_FLOW_H

#include "pathfinding.h"

// The way to one place from everywhere at once. A path is worked out for each walker; a flow field
// once for all of them, so it is the thing for hundreds of foes after one hero, or towers and waves.
//
//   OPXFlow flow = {0};
//   opx_flow_build(&flow, map, &heroTile, 1, NULL);               // when the hero is on another tile
//   Vec2 way = opx_flow_direction(&flow, map, foe->position);     // for every foe, every step
//   opx_flow_free(&flow);

typedef struct {
    int     width, height;
    float*  cost;    // tiles of walking to the nearest goal; negative: no way there
    int8_t* way;     // which neighbour to go to, -1 at a goal or with no way
    void*   heap;    // kept, so building again allocates nothing
} OPXFlow;

// From every tile to the nearest of the goals. `options` as for opx_path_find (NULL for the
// defaults; jumpPoints is ignored). False with no usable goal or no memory.
bool  opx_flow_build(OPXFlow* flow, const OPXTilemap* map, const OPXTileCoord* goals, int goalCount,
                     const OPXPathOptions* options);
// Which way to walk from here: one unit long, towards the middle of the next tile. (0, 0) on a goal,
// outside the map and where there is no way.
Vec2  opx_flow_direction(const OPXFlow* flow, const OPXTilemap* map, Vec2 position);
// How far to walk, in tiles; -1 if there is no way
float opx_flow_distance(const OPXFlow* flow, OPXTileCoord tile);
void  opx_flow_free(OPXFlow* flow);

#endif // OPXIUM_FLOW_H
