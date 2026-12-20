#define _POSIX_C_SOURCE 200809L
#include "opxium/save.h"
#include "save_file.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// ── Files ─────────────────────────────────────────────────────────────────────

static bool save_dir(const OPXProject* project, char* out, size_t capacity) {
    const char* custom = getenv("OPXIUM_SAVE_DIR");
    int n = custom && *custom ? snprintf(out, capacity, "%s", custom)
          : project->saves[0]   ? snprintf(out, capacity, "%s", project->saves)
                                : snprintf(out, capacity, "%s/saves", project->root);
    return n > 0 && (size_t)n < capacity;
}

static bool save_path(const OPXProject* project, const char* name, const char* suffix, char* out, size_t capacity) {
    char dir[OPX_PATH_MAX];
    if (!save_dir(project, dir, sizeof(dir))) return false;
    int n = snprintf(out, capacity, "%s/%s%s", dir, name, suffix);
    return n > 0 && (size_t)n < capacity;
}

static cJSON* read_json(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* text = size >= 0 ? malloc((size_t)size + 1) : NULL;
    bool ok = text && fread(text, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    cJSON* json = NULL;
    if (ok) {
        text[size] = '\0';
        json = cJSON_Parse(text);
        if (json && !cJSON_IsObject(json)) { cJSON_Delete(json); json = NULL; }
    }
    free(text);
    return json;
}

cJSON* opx_save_file_read(const OPXProject* project, const char* name) {
    char path[OPX_PATH_MAX], backup[OPX_PATH_MAX];
    if (!save_path(project, name, ".json", path, sizeof(path)) ||
        !save_path(project, name, ".bak", backup, sizeof(backup)))
        return NULL;
    cJSON* json = read_json(path);
    if (json) return json;
    json = read_json(backup);
    if (json) fprintf(stderr, "[Opxium Save] %s could not be read; using the backup\n", path);
    return json;
}

bool opx_save_file_write(const OPXProject* project, const char* name, const cJSON* json) {
    char dir[OPX_PATH_MAX], path[OPX_PATH_MAX], backup[OPX_PATH_MAX], fresh[OPX_PATH_MAX];
    if (!save_dir(project, dir, sizeof(dir)) || !save_path(project, name, ".json", path, sizeof(path)) ||
        !save_path(project, name, ".bak", backup, sizeof(backup)) ||
        !save_path(project, name, ".tmp", fresh, sizeof(fresh))) {
        fprintf(stderr, "[Opxium Save] The path to the saves folder is too long\n");
        return false;
    }
    if (project->saves[0])   // ~/.local/share may not be there yet
        for (char* p = dir + 1; (p = strchr(p, '/')); p++) { *p = '\0'; mkdir(dir, 0755); *p = '/'; }
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "[Opxium Save] Could not create %s: %s\n", dir, strerror(errno));
        return false;
    }

    char* text = cJSON_Print(json);
    if (!text) return false;
    FILE* f = fopen(fresh, "wb");
    bool ok = f != NULL;
    if (f) {
        ok = fputs(text, f) >= 0 && fputc('\n', f) != EOF && fflush(f) == 0 && fsync(fileno(f)) == 0;
        ok = (fclose(f) == 0) && ok;
    }
    cJSON_free(text);

    // Only a good file may become the backup, or a damaged one would replace the copy that saves us
    if (ok) {
        cJSON* old = read_json(path);
        if (old) {
            cJSON_Delete(old);
            ok = rename(path, backup) == 0;
        }
        ok = ok && rename(fresh, path) == 0;
    }
    if (!ok) {
        fprintf(stderr, "[Opxium Save] Could not write %s: %s\n", path, strerror(errno));
        remove(fresh);
    }
    return ok;
}

bool opx_save_file_exists(const OPXProject* project, const char* name) {
    char path[OPX_PATH_MAX], backup[OPX_PATH_MAX];
    return save_path(project, name, ".json", path, sizeof(path)) &&
           save_path(project, name, ".bak", backup, sizeof(backup)) &&
           (access(path, F_OK) == 0 || access(backup, F_OK) == 0);
}

bool opx_save_file_delete(const OPXProject* project, const char* name) {
    char path[OPX_PATH_MAX];
    if (save_path(project, name, ".json", path, sizeof(path))) remove(path);
    if (save_path(project, name, ".bak", path, sizeof(path))) remove(path);
    return !opx_save_file_exists(project, name);
}

// ── Save games ────────────────────────────────────────────────────────────────
// An OPXSave is the JSON object itself

static cJSON* as_json(const OPXSave* save) { return (cJSON*)(uintptr_t)save; }

static bool slot_ok(const char* slot) {
    bool ok = slot && *slot && slot[0] != '-' && slot[0] != '_' && strlen(slot) <= 64;
    for (const char* c = slot; ok && *c; c++)
        ok = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '-' || *c == '_';
    if (!ok)
        fprintf(stderr, "[Opxium Save] Bad slot name '%s': use up to 64 letters, digits, '-' and '_', "
                        "starting with a letter or digit\n", slot ? slot : "");
    return ok;
}

OPXSave* opx_save_new(void) { return (OPXSave*)cJSON_CreateObject(); }
void     opx_save_free(OPXSave* save) { cJSON_Delete(as_json(save)); }

static bool set_item(OPXSave* save, const char* name, cJSON* item) {
    if (!save || !name || !item) { cJSON_Delete(item); return false; }
    cJSON_DeleteItemFromObjectCaseSensitive(as_json(save), name);
    if (cJSON_AddItemToObject(as_json(save), name, item)) return true;
    cJSON_Delete(item);
    return false;
}

bool opx_save_set_number(OPXSave* save, const char* name, double value) {
    return isfinite(value) && set_item(save, name, cJSON_CreateNumber(value));
}

bool opx_save_set_bool(OPXSave* save, const char* name, bool value) {
    return set_item(save, name, cJSON_CreateBool(value));
}

bool opx_save_set_string(OPXSave* save, const char* name, const char* value) {
    return value && set_item(save, name, cJSON_CreateString(value));
}

bool opx_save_set_numbers(OPXSave* save, const char* name, const double* values, int count) {
    if (count < 0 || (count > 0 && !values)) return false;
    for (int i = 0; i < count; i++)
        if (!isfinite(values[i])) return false;
    return set_item(save, name, count ? cJSON_CreateDoubleArray(values, count) : cJSON_CreateArray());
}

static const cJSON* get_item(const OPXSave* save, const char* name) {
    return save ? cJSON_GetObjectItemCaseSensitive(as_json(save), name) : NULL;
}

double opx_save_number(const OPXSave* save, const char* name, double fallback) {
    const cJSON* item = get_item(save, name);
    return cJSON_IsNumber(item) ? item->valuedouble : fallback;
}

bool opx_save_bool(const OPXSave* save, const char* name, bool fallback) {
    const cJSON* item = get_item(save, name);
    return cJSON_IsBool(item) ? cJSON_IsTrue(item) : fallback;
}

const char* opx_save_string(const OPXSave* save, const char* name, const char* fallback) {
    const cJSON* item = get_item(save, name);
    return cJSON_IsString(item) ? item->valuestring : fallback;
}

int opx_save_numbers(const OPXSave* save, const char* name, double* out, int capacity) {
    const cJSON* list = get_item(save, name);
    if (!cJSON_IsArray(list)) return 0;
    int i = 0;
    const cJSON* item;
    cJSON_ArrayForEach(item, list) {
        if (i < capacity) out[i] = cJSON_IsNumber(item) ? item->valuedouble : 0.0;
        i++;
    }
    return i;
}

bool opx_save_write(const OPXProject* project, const char* slot, const OPXSave* save) {
    return save && slot_ok(slot) && opx_save_file_write(project, slot, as_json(save));
}

OPXSave* opx_save_load(const OPXProject* project, const char* slot) {
    return slot_ok(slot) ? (OPXSave*)opx_save_file_read(project, slot) : NULL;
}

bool opx_save_exists(const OPXProject* project, const char* slot) {
    return slot_ok(slot) && opx_save_file_exists(project, slot);
}

bool opx_save_delete(const OPXProject* project, const char* slot) {
    return slot_ok(slot) && opx_save_file_delete(project, slot);
}
