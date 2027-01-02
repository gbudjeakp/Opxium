#ifndef OPXIUM_SAVE_FILE_H
#define OPXIUM_SAVE_FILE_H

#include "opxium/project.h"
#include "cJSON.h"

// Raw access to the saves folder, shared by save games and the player's key bindings. Files the
// engine writes for itself start with '_', which slot names may not. Internal to the engine.

cJSON* opx_save_file_read(const OPXProject* project, const char* name);   // falls back to the backup
bool   opx_save_file_write(const OPXProject* project, const char* name, const cJSON* json);
bool   opx_save_file_exists(const OPXProject* project, const char* name);
bool   opx_save_file_delete(const OPXProject* project, const char* name);

bool   opx_save_file_make_dir(const OPXProject* project);   // the saves folder; says so if it cannot
bool   opx_save_slot_ok(const char* slot);                  // a name a slot may have; says so if not

// saves/<name><suffix>
bool opx_save_file_path(const OPXProject* project, const char* name, const char* suffix, char* out, size_t capacity);

#define OPX_SAVE_ABOUT "_about"   // the group opx_save_describe writes

#endif // OPXIUM_SAVE_FILE_H
