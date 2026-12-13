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

#endif // OPXIUM_SAVE_FILE_H
