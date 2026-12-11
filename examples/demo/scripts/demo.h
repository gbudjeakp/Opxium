#ifndef DEMO_H
#define DEMO_H

#include "opxium/opxium.h"

// The generated island is drawn as a minimap at this position
#define DEMO_MAP_SIZE   64
#define DEMO_TILE_PX    8.0f
#define DEMO_MAP_X      360.0f
#define DEMO_MAP_Y      24.0f
#define DEMO_PATH_MAX   512
#define DEMO_WALK_SPEED 6.0f // tiles per second

// ECS components
typedef struct { Vec2 value; } DemoPosition;   // world position (1 unit = 1 tile)
typedef struct { int nextTile; } DemoFollower; // index of the next tile in DemoState.path

typedef struct {
    OPXSoundHandle   beep;
    float            volume;
    bool             draggingVolume;
    float            fps;

    OPXTilemap       map;
    OPXTerrainParams terrain;
    OPXTileCoord     path[DEMO_PATH_MAX];
    int              pathLength;

    OPXWorld*        world;
    OPXEntity        walker;
    OPXComponentID   positionId;
    OPXComponentID   followerId;
} DemoState;

bool demo_init(DemoState* state, OpxiumEngine* engine);
void demo_shutdown(DemoState* state);

// Generates a new island with the next seed and puts the walker on land
void demo_regenerate(DemoState* state);

// Finds a path from the walker to `goal` and starts walking it
void demo_walk_to(DemoState* state, OPXTileCoord goal);

Vec2 demo_walker_position(const DemoState* state);
int  demo_walker_next_tile(const DemoState* state); // index into path of the next tile to visit

// Engine update callback: input actions (once per frame)
void demo_update(OpxiumEngine* engine, float dt, void* userData);

#endif // DEMO_H
