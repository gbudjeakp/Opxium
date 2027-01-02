#ifndef OPXIUM_PROJECT_H
#define OPXIUM_PROJECT_H

#include "types.h"
#include <stddef.h>

// Standard game project layout. Every folder below must exist in the project root.
typedef enum {
    OPX_DIR_ASSETS,   // sprites/, tilesets/, tilemaps/, fonts/
    OPX_DIR_AUDIO,    // music and sfx
    OPX_DIR_INPUT,    // controls.json action map
    OPX_DIR_SCENES,   // one <name>.json per level
    OPX_DIR_SCRIPTS,  // gameplay C sources
    OPX_DIR_UI,       // UI layout C sources and themes
    OPX_DIR_CONFIG,   // game.json and other settings
    OPX_DIR_COUNT
} OPXProjectDir;

#define OPX_PATH_MAX 1024
#define OPX_MAX_MODS 32
#define OPX_MOD_NAME 48

typedef struct {
    char root[OPX_PATH_MAX];
    char title[128]; // window title, from config/game.json
    char saves[OPX_PATH_MAX];   // where saves go; empty = <root>/saves
    char mods[OPX_MAX_MODS][OPX_MOD_NAME];   // those that are on, see mods.h
    int  modCount;
    bool shared;                // packed by `opxium share`: nothing in `root` may be written
} OPXProject;

// A game packed by `opxium share` has this file in its root. Its one line is the name of the folder
// for the player's saves.
#define OPX_SHARED_MARK "opxium-share"

// Where a packed game keeps its files, found from where the program itself is. False if this program
// is not one, so the project is the folder the game was started in.
bool opx_project_find_shared(char* out, size_t capacity);

// Folder name for a standard directory, e.g. "assets"
const char* opx_project_dir_name(OPXProjectDir dir);

// Opens a project and verifies every standard folder exists.
// A packed game does not need them: its code is in the program.
// Prints each missing folder and returns OPXIUM_ERROR_PROJECT_INVALID if any are absent.
OpxiumResult opx_project_open(OPXProject* project, const char* root);

// Builds "<root>/<dir>/<relative>". Rejects absolute paths, backslashes and ".." segments.
// If a mod that is on has the file, it is that one's (see mods.h).
// Returns false if the path is rejected or does not fit in `out`.
bool opx_project_resolve(const OPXProject* project, OPXProjectDir dir, const char* relative,
                         char* out, size_t capacity);

// Reads a whole file as a NUL-terminated string; caller frees. Returns NULL if unreadable.
char* opx_project_read_file(const OPXProject* project, OPXProjectDir dir, const char* relative,
                            size_t* outSize);

// Applies config/game.json (title, width, height, fullscreen, hotReload, validation) over `config`.
// A missing file keeps the defaults; an invalid one prints a warning and keeps them.
void opx_project_load_config(OPXProject* project, OpxiumConfig* config);

// Builds "<root>/build/<relative>", where `make` puts a game's compiled shaders. Same rules as above.
bool opx_project_build_path(const OPXProject* project, const char* relative, char* out, size_t capacity);

// Resolves a path inside the engine install (shaders, default font).
// Uses $OPXIUM_ROOT if set, then the engine inside a packed game, then the directory the engine was built in.
bool opx_engine_resource_path(const char* relative, char* out, size_t capacity);

#endif // OPXIUM_PROJECT_H
