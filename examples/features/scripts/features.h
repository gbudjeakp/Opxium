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

// ── Page 3: heights seen from above ───────────────────────────────────────────

typedef struct {
    OPXTilemap          map;
    OPXBody25           hero;
    OPXMovingPlatform25 platforms[2];   // a ferry and a lift
    bool                jumpPressed;
    OPXSoundHandle      thud;
} Heights;

bool heights_init(Heights* h, OpxiumEngine* engine);
void heights_update(Heights* h, OpxiumEngine* engine);
void heights_fixed_update(Heights* h, OpxiumEngine* engine, float dt);
void heights_draw(Heights* h, OpxiumEngine* engine);

// ── Pages 4 and 5: rigid bodies, and joints between them ──────────────────────

#define BALL_COUNT 12

typedef struct {
    bool           machines;            // page 5: things with joints
    uint32_t       car, motors[2];      // the car and the joints of its wheels
    uint32_t       balls[BALL_COUNT];   // the last few thrown; the oldest goes when a new one comes
    int            thrown;
    Vec2           aim;                 // under the mouse, in metres
    OPXPhysicsHit  hit;                 // what is in the way, if anything
    bool           blocked;
    OpxiumEngine*  engine;              // for the collision callback
    OPXSoundHandle knock;
} Crates;

void crates_init(Crates* c, OpxiumEngine* engine);
void crates_reset(Crates* c, OpxiumEngine* engine);
void crates_update(Crates* c, OpxiumEngine* engine, bool machines, bool mouseFree);
void crates_draw(Crates* c, OpxiumEngine* engine);

// ── Page 6: particles ─────────────────────────────────────────────────────────

typedef struct {
    OPXParticles particles;
    float        rain, fire, smoke;   // owed to each stream
} Sparks;

bool sparks_init(Sparks* s);
void sparks_update(Sparks* s, OpxiumEngine* engine, float dt, bool mouseFree);
void sparks_draw(const Sparks* s, OpxiumEngine* engine);

// ── Everything ────────────────────────────────────────────────────────────────

// ── Page 7: the interface ─────────────────────────────────────────────────────

typedef struct {
    OPXArt*      frame;
    OPXArtPlayer gem;
    int          chosen;
} Interface;

void interface_init(Interface* page, OpxiumEngine* engine);
void interface_ui(Interface* page, OpxiumEngine* engine, const OPXUIInput* input);   // ui/interface.c

typedef enum { PAGE_MOVEMENT, PAGE_WORLDS, PAGE_HEIGHTS, PAGE_CRATES, PAGE_MACHINES, PAGE_SPARKS, PAGE_INTERFACE, PAGE_COUNT } Page;

typedef struct {
    Page         page;
    Movement     movement;
    Worlds       worlds;
    Heights      heights;
    Crates       crates;
    Sparks       sparks;
    Interface    interface;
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
