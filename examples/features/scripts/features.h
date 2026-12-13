#ifndef FEATURES_H
#define FEATURES_H

#include "opxium/opxium.h"

// ── Page 1: side view ─────────────────────────────────────────────────────────

#define LIFT_COUNT  2
#define CRATE_COUNT 3

typedef struct {
    OPXTilemap        map;
    OPXPlatformBody   hero;
    OPXMovingPlatform lifts[LIFT_COUNT];
    Vec2              crates[CRATE_COUNT];
    bool              jumpPressed, jumpReleased, dropPressed;   // remembered until a fixed step
    float             laserAngle;
} Movement;

bool movement_init(Movement* m);
void movement_update(Movement* m, OpxiumEngine* engine);
void movement_fixed_update(Movement* m, OpxiumEngine* engine, float dt);
void movement_draw(Movement* m, OpxiumEngine* engine);

// ── Page 2: generated worlds ──────────────────────────────────────────────────

typedef enum { WORLD_ISLAND, WORLD_CAVE, WORLD_ROOMS, WORLD_KINDS } WorldKind;

#define PATH_MAX_TILES 4096

typedef struct {
    OPXTilemap    map;
    WorldKind     kind;
    uint32_t      seed;
    Vec2          walker;                 // in world units
    OPXPathQueue  paths;
    OPXPathTicket ticket;
    OPXTileCoord  route[PATH_MAX_TILES];  // as found, tile by tile
    int           routeLength;
    OPXTileCoord  path[PATH_MAX_TILES];   // smoothed; the walker follows this one
    int           pathLength, pathNext;
} Worlds;

bool worlds_init(Worlds* w);
void worlds_shutdown(Worlds* w);
void worlds_update(Worlds* w, OpxiumEngine* engine, bool mouseFree);
void worlds_fixed_update(Worlds* w, float dt);
void worlds_draw(Worlds* w, OpxiumEngine* engine);

// ── Everything ────────────────────────────────────────────────────────────────

typedef struct {
    int          page;         // 0 movement, 1 worlds
    Movement     movement;
    Worlds       worlds;
    bool         menuOpen;
    char         rebinding[OPX_ACTION_NAME_MAX];   // the action waiting for a key, or ""
    char         message[96];  // last thing the menu did
    OPXTextField name;
    bool         editingName;
    int          visits;       // how many times this was started, from the save file
} Features;

bool features_init(Features* f, OpxiumEngine* engine);
void features_shutdown(Features* f);
void features_save(Features* f, OpxiumEngine* engine);
void features_update(OpxiumEngine* engine, float dt, void* userData);
void features_fixed_update(OpxiumEngine* engine, float dt, void* userData);
void features_draw(OpxiumEngine* engine, float dt, void* userData);

// Draws a rectangle given in world units
void draw_world_rect(OpxiumEngine* engine, float x, float y, float w, float h, const uint8_t color[3], int layer);
// Draws a line of small squares between two points in the world
void draw_world_line(OpxiumEngine* engine, Vec2 from, Vec2 to, const uint8_t color[3]);

#endif // FEATURES_H
