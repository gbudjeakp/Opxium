#ifndef OPXIUM_MAPFILE_H
#define OPXIUM_MAPFILE_H

#include "scene.h"
#include <stddef.h>

// Maps drawn in Tiled (mapeditor.org) or LDtk (ldtk.io), the two popular free map editors. Put the
// map file in scenes/ and its tileset picture anywhere under assets/, then:
//
//   opx_scene_change(engine, "forest");          // scenes/forest.tmj (or .json, or .ldtk)
//   opx_scene_change(engine, "world:Level_2");   // one level of scenes/world.ldtk
//
// The map loads like any other level: its objects or entities go to your spawners (see
// opx_scene_register) with their custom properties, and saving the map in the editor restarts it in
// the running game.
//
// What a tile is (solid, a ladder, ...) is said in the editor:
//
//   Tiled  a custom property on a tile in the tileset, or on a whole layer: a bool named blocked,
//          oneway, hazard or ladder (also solid, wall, platform, spikes, climb, ...), an int named
//          height, a string slope ("up", "down", "up_low", ...), or a class of one of those names.
//          A layer called "collision" (or with the bool property collision) is not drawn; anything
//          painted on it is solid unless its tiles say otherwise.
//   LDtk   IntGrid values named like the bools above ("wall", "ladder", ...), or enum tags with those
//          names on tiles of the tileset. An IntGrid layer called "collision" makes every value solid.
//
// Custom properties of the map (Tiled) or level fields (LDtk) set the rest: mode ("sideview2d" or
// "topdown25d"), zoom, heightScale and music.
//
// Not supported: Tiled's XML files (.tmx; save as JSON instead), infinite Tiled maps, compressed
// tile layers (use CSV or uncompressed Base64), tiles from more than one tileset picture in one map,
// flipped and turned tiles (drawn unturned), and isometric or hexagonal maps.

// Reads a file next to the map (an external tileset, a level saved in its own file): `path` is
// relative to the map's folder. Returns text from malloc, or NULL.
typedef char* (*OPXMapReadFn)(const char* path, void* userData);

typedef struct {
    const char*  folder;     // where the map is, from the project folder: "scenes". Paths to
                             // pictures in it are made relative to assets/ from here
    OPXMapReadFn read;       // NULL: external tilesets and levels cannot be read
    void*        userData;
} OPXMapFileOptions;

// Fill a scene from the text of a map file: its map, layers, tileset, entities and settings. Need no
// engine or GPU. Print what is wrong and return false if the map cannot be used.
bool opx_tiled_parse(OPXScene* scene, const char* name, const char* json, const OPXMapFileOptions* options);
// `level` is the identifier of the level to read, or NULL for the first
bool opx_ldtk_parse(OPXScene* scene, const char* name, const char* json, const char* level,
                    const OPXMapFileOptions* options);

// True if the JSON text looks like a Tiled map rather than an Opxium scene file
bool opx_mapfile_is_tiled(const char* json);

// The OPX_TILE_ flags a name in a map editor stands for ("Solid" is OPX_TILE_BLOCKED); 0 if none
uint8_t opx_mapfile_flags_named(const char* name);

// `relative` is a path from `folder`; writes the same file's path from assets/. False if the file
// is not under assets/.
bool opx_mapfile_asset_path(const char* folder, const char* relative, char* out, size_t capacity);

#endif // OPXIUM_MAPFILE_H
