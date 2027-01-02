#ifndef OPXIUM_MODS_H
#define OPXIUM_MODS_H

#include "project.h"

// Changes to a game made by its players: other pictures, sounds and levels, without your source code.
// Turn it on with "mods": true in config/game.json. A mod is a folder that looks like the game's own:
//
//   mods/winter/mod.json                       {"title": "Winter", "author": "Ana", "about": "Snow!"}
//   mods/winter/assets/sprites/hero.png        instead of the game's assets/sprites/hero.png
//   mods/winter/scenes/tower.json              a level, changed or new
//   mods/winter/audio/music/town.ogg
//
// Whatever a mod has in assets, audio, scenes or ui takes the place of the game's file of that name;
// what it does not have stays the game's. If two mods have the same file, the last by name wins. In a
// game packed with `opxium share` the folder is among the player's saves, so an update of the game
// leaves it alone; opx_mods_folder says where, to show the player.
//
// A mod has no code of its own: what it can change is what your game reads from files. The more of the
// game that is in files (items.json, quests, stories, legends), the more a mod can do.

typedef struct {
    char name[OPX_MOD_NAME];    // of its folder
    char title[64], author[64], about[256];
    bool on;
} OPXMod;

// All there are, on or off. Gives how many, at most `most`.
int  opx_mods_list(const OPXProject* project, OPXMod* out, int most);
// Remembered among the saves. What is read from now on follows it: start the level again, or the game.
bool opx_mod_turn(OPXProject* project, const char* name, bool on);
bool opx_mods_folder(const OPXProject* project, char* out, size_t capacity);

// Used by the engine: finds the mods that are on
void opx_mods_open(OPXProject* project);

#endif // OPXIUM_MODS_H
