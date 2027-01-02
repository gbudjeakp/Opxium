#ifndef OPXIUM_SAVE_H
#define OPXIUM_SAVE_H

#include "project.h"

// Saving progress to disk. A save is a list of named values, written as JSON to
// <project>/saves/<slot>.json (the folder is made when needed; set OPXIUM_SAVE_DIR to use another).
//
//   OPXSave* save = opx_save_new();
//   opx_save_set_number(save, "coins", game->coins);
//   opx_save_set_string(save, "level", "tower");
//   opx_save_write(&engine->project, "slot1", save);
//   opx_save_free(save);
//
//   OPXSave* save = opx_save_load(&engine->project, "slot1");   // NULL if there is none
//   if (save) {
//       game->coins = (int)opx_save_number(save, "coins", 0);
//       opx_save_free(save);
//   }
//
// Slot names use letters, digits, '-' and '_' and start with a letter or digit. Reading functions
// take a fallback for values an older save does not have, and accept a NULL save.

typedef struct OPXSave OPXSave;

OPXSave* opx_save_new(void);
void     opx_save_free(OPXSave* save);

// Setting a name again replaces its value. False when out of memory, or for numbers that are not
// finite (JSON cannot hold them).
bool opx_save_set_number(OPXSave* save, const char* name, double value);
bool opx_save_set_bool(OPXSave* save, const char* name, bool value);
bool opx_save_set_string(OPXSave* save, const char* name, const char* value);
bool opx_save_set_numbers(OPXSave* save, const char* name, const double* values, int count);

double      opx_save_number(const OPXSave* save, const char* name, double fallback);
bool        opx_save_bool(const OPXSave* save, const char* name, bool fallback);
const char* opx_save_string(const OPXSave* save, const char* name, const char* fallback); // valid until the save is freed
// Copies up to `capacity` numbers and returns how many the save holds (0 if there is no such list)
int         opx_save_numbers(const OPXSave* save, const char* name, double* out, int capacity);

// ── Groups, and lists of groups ───────────────────────────────────────────────
// A group is a save inside a save, and everything above works on it:
//
//   OPXSave* hero = opx_save_group(save, "hero");
//   opx_save_set_number(hero, "x", hero.x);
//   for (int i = 0; i < count; i++) opx_save_set_string(opx_save_add(save, "foes"), "kind", foes[i].kind);
//
//   const OPXSave* hero = opx_save_get_group(save, "hero");        // NULL if it has none, which is fine
//   for (int i = 0; i < opx_save_count(save, "foes"); i++) spawn(opx_save_string(opx_save_at(save, "foes", i), "kind", "rat"));
//
// They belong to the save they are in: never free one.

OPXSave*       opx_save_group(OPXSave* save, const char* name);   // the one there is, or a new one; NULL out of memory
const OPXSave* opx_save_get_group(const OPXSave* save, const char* name);
OPXSave*       opx_save_add(OPXSave* save, const char* list);     // a new group at the end of a list
int            opx_save_count(const OPXSave* save, const char* list);
const OPXSave* opx_save_at(const OPXSave* save, const char* list, int index);
void           opx_save_remove(OPXSave* save, const char* name);  // a value, a group or a list

// ── Saves from older versions of a game ───────────────────────────────────────
// Give the save a version when writing, and bring an old one up to date after loading:
//
//   static bool step(OPXSave* save, int from, void* data) {
//       if (from == 1) opx_save_set_number(save, "coins", opx_save_number(save, "gold", 0) * 10);   // 1 to 2
//       return true;
//   }
//   if (!opx_save_upgrade(save, 3, step, NULL)) ...   // from a newer game, or step said no

typedef bool (*OPXSaveStep)(OPXSave* save, int from, void* data);
void opx_save_set_version(OPXSave* save, int version);
int  opx_save_version(const OPXSave* save);   // 0 for a save that was never given one
bool opx_save_upgrade(OPXSave* save, int version, OPXSaveStep step, void* data);   // calls step for each version on the way

// ── A list of slots to choose from ────────────────────────────────────────────

typedef struct {
    char    slot[65];
    char    place[64];        // what opx_save_describe was given
    double  played;           // seconds
    int64_t when;             // when it was written: seconds since 1970, for localtime() and strftime()
} OPXSaveSlot;

// Call before opx_save_write: where the player is and how long they have played
bool opx_save_describe(OPXSave* save, const char* place, double secondsPlayed);
// The saves there are, the newest first. Returns how many, which may be more than `most`. Saves without
// a description are left out, so settings kept in a save are not in the list.
int  opx_save_slots(const OPXProject* project, OPXSaveSlot* out, int most);

// A small picture of the game for the slot, taken of the next frame, without the UI. Get it back with
// opx_save_picture, to show with opx_ui_image; OPX_INVALID_TEXTURE if the slot has none. Needs the engine.
struct OpxiumEngine;
void opx_save_take_picture(struct OpxiumEngine* engine, const char* slot);
struct OPXTextureHandle opx_save_picture(struct OpxiumEngine* engine, const char* slot);

// Writes the slot. The old file is kept as <slot>.bak until the new one is safely on disk, so a
// crash or a full disk never loses both. Returns false (and prints why) on failure.
bool opx_save_write(const OPXProject* project, const char* slot, const OPXSave* save);

// Reads a slot; free the result. Falls back to the backup if the file is damaged. NULL if neither
// can be read.
OPXSave* opx_save_load(const OPXProject* project, const char* slot);

bool opx_save_exists(const OPXProject* project, const char* slot);
bool opx_save_delete(const OPXProject* project, const char* slot); // true if it is gone, backup included

#endif // OPXIUM_SAVE_H
