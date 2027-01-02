#ifndef OPXIUM_LEVEL_H
#define OPXIUM_LEVEL_H

#include "scene.h"
#include "art.h"

// A level drawn with text in your C code. The picture shows where things are, and the legend says
// what each character means:
//
//     static const OPXLevel MEADOW = {
//         .mode  = OPX_SCENE_SIDEVIEW_2D,
//         .tiles = "tilesets/tiles_18x18.png",
//         .zoom  = 3,
//         .rows  = {
//             "..........o.o...",
//             ".........=====..",
//             "..P............F",
//             "########..######",
//         },
//         .legend = {
//             {'#', .tile = 4, .top = 22, .flags = OPX_TILE_BLOCKED},
//             {'=', .tile = 49,           .flags = OPX_TILE_ONEWAY},
//             {'o', .spawn = "coin", .value = 10},
//             {'P', .spawn = "player"},
//             {'F', .spawn = "flag"},
//         },
//     };
//
//     opx_level_register(engine, "meadow", &MEADOW, NULL);
//     opx_scene_change(engine, "meadow");
//
// '.' and ' ' are empty unless the legend says something else. Rows may have different lengths.

#define OPX_LEVEL_MAX_ROWS   256
#define OPX_LEVEL_MAX_LEGEND 64
#define OPX_MAX_LEVELS       64

typedef struct {
    char        symbol;
    int         tile;     // frame number in the tiles picture (`make art FILE=...` numbers them)
    int         top;      // another frame for where there is open space above, like grass on dirt; 0 = the same
    int         height;   // height level, for top-down 2.5D maps
    uint8_t     flags;    // OPX_TILE_BLOCKED, OPX_TILE_ONEWAY, ...
    const char* spawn;    // the type of entity to create here (see opx_scene_register). Such a symbol
                          // draws no tile of its own unless `tile` is set
    float       value;    // passed on to the spawner as entity->value: worth, speed, anything
    char        on;       // the symbol whose tile lies under this one: {'o', .spawn = "coin", .on = 'g'}
    int         frames;   // an animated tile: this many frames, starting at `tile`
    float       fps;      // 0 = 4 frames a second
    const char* shader;   // draws the tile with assets/shaders/<shader>, for example "water.frag"
} OPXLegend;

typedef struct OPXLevel {
    OPXSceneMode mode;

    // The tiles: a picture under assets/ that says how it is cut in its name (tiles_16x16.png) or
    // here, or pixels typed in C
    const char*        tiles;
    int                tileW, tileH, tileSpacing;
    const OPXPixelArt* pixels;

    // The map: typed here, or in a text file under scenes/ that you can edit while the game runs,
    // or left out, with the size given instead, for `build` to fill in
    const char* rows[OPX_LEVEL_MAX_ROWS];
    const char* file;
    int         width, height;
    OPXLegend   legend[OPX_LEVEL_MAX_LEGEND];

    // Optional: called after the picture is read and before anything is spawned. Change or generate
    // tiles in scene->map, add things with opx_scene_add, or clear what your game remembers from
    // the last level. userData is what opx_level_register was given.
    void (*build)(OPXScene* scene, void* userData);

    float       zoom;            // 0 = 1
    float       heightScale;     // pixels per height level; 0 = half a tile (a quarter for ISOMETRIC)
    uint8_t     background[3];   // RGB
    uint8_t     ambient[3];      // RGB, the light everywhere (see opx_ambient); left out: daylight
    float       diamondH;        // ISOMETRIC: height of a tile's diamond in pixels; 0 = half its width
    const char* music;           // under audio/
} OPXLevel;

typedef struct {
    char            name[OPX_SCENE_NAME_MAX];
    const OPXLevel* level;
    void*           userData;
    char*           edited;     // rows changed in the editor and not in a file yet, see editor.h
} OPXLevelEntry;

// Makes the level known by name to opx_scene_change. The level is not copied, so it has to stay
// around (make it static). Registering a name again replaces it. False if there are too many.
bool opx_level_register(OpxiumEngine* engine, const char* name, const OPXLevel* level, void* userData);

// Turns a level into a scene's map and entities. Needs no engine or GPU. `text` is the picture if
// it comes from a file, or NULL to use level->rows. `tileCount` is how many tiles the tileset has,
// to check the legend against; 0 skips that. Prints mistakes with their row and column.
bool opx_level_build(OPXScene* scene, const char* name, const OPXLevel* level, const char* text,
                     float tileSize, int tileCount, void* userData);

// Looks for mistakes in every registered level: symbols that are not in the legend, tiles that are not in the
// picture, things nobody registered a spawner for, files that are not there. Prints them and gives how
// many there are. `make check` (or `opxium check`) in a game's folder does this and nothing else, and fails
// if there are any, so it can be run by whatever builds your game.
int opx_levels_check(OpxiumEngine* engine);

// Used by the engine
// Works out one tile again after its symbol changed. `rows` is w * h symbols.
void opx_level_place(const OPXLevel* level, const char* rows, int w, int h, OPXTilemap* map, int x, int y);
const OPXLegend* opx_level_symbol(const OPXLevel* level, char symbol);
char* opx_level_rows(OpxiumEngine* engine, const OPXLevelEntry* entry, int* w, int* h);   // as w * h symbols; free it
const OPXLevelEntry* opx_level_find(const OpxiumEngine* engine, const char* name);
bool opx_level_load(OpxiumEngine* engine, OPXScene* scene, const OPXLevelEntry* entry);

#endif // OPXIUM_LEVEL_H
