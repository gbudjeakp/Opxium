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

// Writes the slot. The old file is kept as <slot>.bak until the new one is safely on disk, so a
// crash or a full disk never loses both. Returns false (and prints why) on failure.
bool opx_save_write(const OPXProject* project, const char* slot, const OPXSave* save);

// Reads a slot; free the result. Falls back to the backup if the file is damaged. NULL if neither
// can be read.
OPXSave* opx_save_load(const OPXProject* project, const char* slot);

bool opx_save_exists(const OPXProject* project, const char* slot);
bool opx_save_delete(const OPXProject* project, const char* slot); // true if it is gone, backup included

#endif // OPXIUM_SAVE_H
