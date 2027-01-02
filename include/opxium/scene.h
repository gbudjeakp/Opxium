#ifndef OPXIUM_SCENE_H
#define OPXIUM_SCENE_H

#include "types.h"
#include "ecs.h"
#include "audio.h"
#include "tilemap_draw.h"

// A scene is one level: a tilemap, a tileset to draw it with, a list of things to spawn and
// optional music. You can write one in two ways: as a picture made of text in your C code (see
// level.h, the easiest), or as a file, scenes/<name>.json:
//
//   {
//     "mode": "topdown25d",                         // or "sideview2d" or "isometric"
//     "tilemap": "tilemaps/island.json",            // under assets/
//     "tileset": { "texture": "tilesets/town.png", "tileW": 16, "tileH": 16, "spacing": 1 },
//     "camera":  { "zoom": 4, "heightScale": 8 },   // optional
//     "music": "music/island.ogg",                  // optional, under audio/
//     "background": [135, 206, 235],                // optional sky colour, RGB 0-255
//     "ambient": [90, 90, 140],                     // optional light, see opx_ambient; left out: daylight
//     "entities": [
//       { "type": "coin",   "tile": [5, 7], "props": { "value": 10 } },
//       { "type": "player", "tile": [2, 2], "z": 1 }
//     ]
//   }
//
// Tiles of an isometric scene are pictures of diamonds, "tileW" wide. The diamond is at the bottom of
// the picture and half as high as wide, unless "diamondH" in the tileset says another height.
//
// Tile positions are in tiles; an entity is placed at the centre of its tile.
//
// A third way: draw the map in Tiled or LDtk and save it in scenes/ (forest.tmj, world.ldtk). It
// loads with the same opx_scene_change; see mapfile.h for what is read from it.

#define OPX_SCENE_NAME_MAX    64
#define OPX_SCENE_TYPE_MAX    32
#define OPX_SCENE_MAX_TYPES   32

typedef enum {
    OPX_SCENE_TOPDOWN_25D,  // top-down with tile heights; characters walk, jump and fall off ledges
    OPX_SCENE_SIDEVIEW_2D,  // side view; characters run and jump under gravity
    OPX_SCENE_ISOMETRIC,    // the same world as TOPDOWN_25D, seen from a corner: diamonds and blocks
} OPXSceneMode;

typedef struct {
    char         type[OPX_SCENE_TYPE_MAX];
    Vec3         position;     // world position (tile centre; z is height in levels)
    int          tileX, tileY;
    bool         hasZ;         // the file gave an explicit "z"; otherwise z is the tile's height
    bool         hasPosition;  // placed anywhere, not on a tile centre (objects from Tiled and LDtk)
    float        value;        // the "value" of its props or legend entry, 0 if it has none
    struct cJSON* props;       // the entity's "props" object, or NULL. Owned by the scene.
} OPXSceneEntity;

// A picture that tiles of the map come from, and a tile that is not simply one of the first picture's:
// it is from another, or flipped. Such tiles get ids after those of the first picture. See mapfile.h.
#define OPX_SCENE_MAX_PICTURES 16
#define OPX_FLIP_X    1
#define OPX_FLIP_Y    2
#define OPX_FLIP_TURN 4   // over its diagonal, before the other two: with one of them, a quarter turn

typedef struct { char file[128]; int tileW, tileH, spacing, margin, count; } OPXTilePicture;
// `of` is the tile in the editor and `frame` what is shown, which differ for some animated tiles.
// `follows`: another frame of the one before.
typedef struct { uint16_t of, frame; uint8_t picture, flip; bool follows; } OPXTilePart;

typedef struct OPXScene {
    char         name[OPX_SCENE_NAME_MAX];
    OPXSceneMode mode;

    // From the file, not yet loaded
    char         tilemapFile[128];
    char         tilesetFile[128];
    int          tileW, tileH, tileSpacing, tileMargin;
    char         sourceFile[128];   // a map from Tiled or LDtk, under scenes/; "" otherwise
    char         musicFile[128];
    bool         hasBackground;
    uint8_t      background[3];
    float        zoom;
    float        heightScale;
    float        diamondH;     // ISOMETRIC: height of a tile's diamond in pixels; 0 = half its width
    bool         hasAmbient;
    uint8_t      ambient[3];

    OPXSceneEntity* entities;
    int             entityCount;

    // Loaded by opx_scene_load
    OPXTilemap     map;
    OPXTilemap*    layers;       // more tiles drawn over `map` (layers from Tiled and LDtk). Only their
    int            layerCount;   // ids are used: what is solid is all in `map`
    OPXTileset     tileset;
    bool           hasMap, hasTileset;
    OPXTilePicture pictures[OPX_SCENE_MAX_PICTURES];
    int            pictureCount;
    OPXTilePart*   parts;        // ids pictures[0].count and up
    int            partCount;
    OPXSoundHandle music;

    // ECS entities created while spawning: the ones whose opx_entity_birth is in this range. They
    // are destroyed again when the scene unloads.
    uint64_t       firstSpawned, lastSpawned;

    struct cJSON*  document;   // owns the strings that entities point into
} OPXScene;

// ── Spawning ──────────────────────────────────────────────────────────────────

// What a spawner is given for each entity in the scene file. Create ECS entities in `world`;
// the scene remembers them and destroys them when it unloads.
typedef struct {
    OpxiumEngine*         engine;   // NULL when spawning in a unit test
    OPXWorld*             world;
    const OPXScene*       scene;
    const OPXSceneEntity* entity;
    void*                 userData;
} OPXSpawnContext;

typedef void (*OPXSpawnFn)(const OPXSpawnContext* ctx);

typedef struct {
    struct { char type[OPX_SCENE_TYPE_MAX]; OPXSpawnFn fn; void* userData; } entries[OPX_SCENE_MAX_TYPES];
    int count;
} OPXSpawnRegistry;

// Tells the scene system how to create the entity type `type` ("coin", "player", ...).
// Registering a type again replaces it. False if the registry is full or `type` is too long.
bool opx_spawn_register(OPXSpawnRegistry* registry, const char* type, OPXSpawnFn fn, void* userData);

// Adds an entity at a tile to a scene that is being built (see OPXLevel.build). Returns NULL if
// the type name is too long or memory runs out. The pointer is good until the next call.
OPXSceneEntity* opx_scene_add(OPXScene* scene, const char* type, int tileX, int tileY);

// ── Entity properties ─────────────────────────────────────────────────────────

double      opx_entity_prop_number(const OPXSceneEntity* entity, const char* name, double fallback);
const char* opx_entity_prop_string(const OPXSceneEntity* entity, const char* name, const char* fallback);

// ── Parsing and loading ───────────────────────────────────────────────────────

// Reads a scene description. Needs no engine or GPU, so it can be tested on its own.
// Returns false (and prints why) for bad JSON, an unknown mode or a missing tilemap.
bool opx_scene_parse(OPXScene* scene, const char* name, const char* json);

// Creates the entities in scene->entities using the registry. Returns how many were created;
// entities whose type has no spawner are reported and skipped.
int  opx_scene_spawn(OPXScene* scene, const OPXSpawnRegistry* registry, OpxiumEngine* engine, OPXWorld* world);

// Destroys the spawned ECS entities, the map, the document and everything else the scene owns
void opx_scene_free(OPXScene* scene, OPXWorld* world);

// ── Using scenes from a game ──────────────────────────────────────────────────

// Registers a spawner on the engine's registry. Do this before the first opx_scene_change.
bool opx_scene_register(OpxiumEngine* engine, const char* type, OPXSpawnFn fn, void* userData);

// Switches to the level registered as `name`, or else scenes/<name>.json, at the start of the next frame (never in the middle of a
// system, so it is safe to call from update code). The old scene's entities are destroyed.
void opx_scene_change(OpxiumEngine* engine, const char* name);

// Draws the scene's tilemap with the engine camera. The engine already does this every frame
// before your draw callback, so you only call it yourself for custom ordering.
void opx_scene_draw(OpxiumEngine* engine);

// Keeps someone in sight in an isometric scene: raised tiles in front of them become see-through this
// frame. Call it every frame from your update function, for the hero and who else matters (at most 16).
void opx_scene_keep_in_sight(OpxiumEngine* engine, Vec3 who);

// Starts the current scene again from the beginning
void opx_scene_restart(OpxiumEngine* engine);

// Called by the engine at the start of every frame to carry out a pending opx_scene_change
void opx_scene_apply_pending(OpxiumEngine* engine);

#endif // OPXIUM_SCENE_H
