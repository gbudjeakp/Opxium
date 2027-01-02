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

// ── Page 8: the toolkit ───────────────────────────────────────────────────────

#define TOOLKIT_BALLS 24

typedef struct {
    OPXTilemap      map;
    OPXTileset      tiles;
    uint32_t        seed;
    OPXPlatformBody hero;
    bool            facingLeft, jumpPressed, jumpReleased;
    OPXArea         pad;
    OPXSpring       squash;              // of the pad's spring
    int             bounces;
    OPXProjectile   balls[TOOLKIT_BALLS];
    int             ballCount;           // thrown; the oldest is replaced
} Toolkit;

bool toolkit_init(Toolkit* t, OpxiumEngine* engine);
void toolkit_update(Toolkit* t, OpxiumEngine* engine);
void toolkit_fixed_update(Toolkit* t, OpxiumEngine* engine, float dt);
void toolkit_draw(Toolkit* t, OpxiumEngine* engine);

// ── Page 9: ready-made controls ───────────────────────────────────────────────

typedef struct {
    float        health, mana, loading, time;
    float        music, effects;
    int          lives, quality, theme, hand;
    bool         timer, shake, dialog;
    OPXTextField name;
} WidgetsPage;

void widgets_page_reset(WidgetsPage* w);
void widgets_page_update(WidgetsPage* w, float dt);
void widgets_page_ui(WidgetsPage* w, OpxiumEngine* engine);   // ui/widgets_page.c

// ── Page 10: a story with stats, checks and menu screens ──────────────────────

typedef struct {
    OPXStory*   story;
    OPXStats    hero;
    OPXXp       xp;
    double      xpSeen;          // the story's "xp" already put into levels
    bool        worn[4];
    int         tab;
    OPXMenu     menu;
    float       music, effects, ui;
    char        log[96];
    const char* checkedAt;       // the passage the last check was written down for
} StoryPage;

bool story_page_init(StoryPage* s, OpxiumEngine* engine);
void story_page_shutdown(StoryPage* s);
void story_page_update(StoryPage* s, OpxiumEngine* engine);
void story_page_ui(StoryPage* s, OpxiumEngine* engine);   // ui/story_page.c

// ── Page 11: a crowd after one hero ───────────────────────────────────────────

#define FIGHT_FOES 14

typedef struct {
    Vec2      at, facing;
    int       health, heard;
    float     hurt;
    OPXMemory memory;
    OPXAttack bite;
} Foe;

typedef struct {
    OPXTilemap     map;
    OPXFlow        flow;
    OPXTileCoord   goal;
    OPXWorldSenses noises;
    OPXTokens      turns;
    Foe            foes[FIGHT_FOES];
    Vec2           hero, look;
    OPXStats       stats;
    OPXArtPlayer   player;
    OPXArtMachine  states;
    OPXAttack      swing;
    OPXTrail       trail;
    OPXGhosts      ghosts;
    float          dash, time;
    int            felled;
} Fight;

bool fight_init(Fight* f, OpxiumEngine* engine);
void fight_shutdown(Fight* f);
void fight_update(Fight* f, OpxiumEngine* engine, float dt);
void fight_draw(Fight* f, OpxiumEngine* engine);

// ── Page 12: an isometric courtyard at night ──────────────────────────────────

typedef struct {
    OPXTilemap      map;
    OPXTileset      tiles;
    OPXArt*         heroArt;
    OPXShaderHandle shockwave;
    Vec2            hero, burst;
    OPXTileCoord    picked;
    float           time, age, reach, night;
} Night;

bool night_init(Night* n, OpxiumEngine* engine);
void night_shutdown(Night* n);
void night_update(Night* n, OpxiumEngine* engine, float dt);
void night_draw(Night* n, OpxiumEngine* engine);

// ── Page 13: two views, weather, and bags ─────────────────────────────────────

typedef struct {
    OPXTilemap map;
    OPXTileset tiles;
    OPXArt*    tree;
    OPXArt*    person;
    Vec2       who[2];
    OPXWeather weather;
    OPXItems   items;
    OPXBag     pack, chest;
    OPXBagView hand;
    float      time;
} Storm;

bool storm_init(Storm* s, OpxiumEngine* engine);
void storm_shutdown(Storm* s);
void storm_update(Storm* s, OpxiumEngine* engine, float dt);
void storm_draw(Storm* s, OpxiumEngine* engine);
void storm_ui(Storm* s, OpxiumEngine* engine);

typedef enum { PAGE_MOVEMENT, PAGE_WORLDS, PAGE_HEIGHTS, PAGE_CRATES, PAGE_MACHINES, PAGE_SPARKS, PAGE_INTERFACE,
               PAGE_TOOLKIT, PAGE_WIDGETS, PAGE_STORY, PAGE_FIGHT, PAGE_NIGHT, PAGE_STORM, PAGE_COUNT } Page;

typedef struct {
    Page         page;
    Movement     movement;
    Worlds       worlds;
    Heights      heights;
    Crates       crates;
    Sparks       sparks;
    Interface    interface;
    Toolkit      toolkit;
    WidgetsPage  widgets;
    StoryPage    story;
    Fight        fight;
    Night        night;
    Storm        storm;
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
