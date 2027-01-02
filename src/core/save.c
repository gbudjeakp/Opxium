#include "opxium/save.h"
#include "save_file.h"
#include "platform.h"
#include <dirent.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

bool opx_save_file_path(const OPXProject* project, const char* name, const char* suffix, char* out, size_t capacity) {
    return save_path(project, name, suffix, out, capacity);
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

bool opx_save_file_make_dir(const OPXProject* project) {
    char dir[OPX_PATH_MAX];
    if (!save_dir(project, dir, sizeof(dir))) return false;
    if (project->saves[0])   // ~/.local/share may not be there yet
        for (char* p = dir + 1; (p = strchr(p, '/')); p++) { *p = '\0'; opx_platform_make_dir(dir); *p = '/'; }
    if (!opx_platform_make_dir(dir)) {
        fprintf(stderr, "[Opxium Save] Could not create %s: %s\n", dir, strerror(errno));
        return false;
    }
    return true;
}

bool opx_save_file_write(const OPXProject* project, const char* name, const cJSON* json) {
    char path[OPX_PATH_MAX], backup[OPX_PATH_MAX], fresh[OPX_PATH_MAX];
    if (!save_path(project, name, ".json", path, sizeof(path)) ||
        !save_path(project, name, ".bak", backup, sizeof(backup)) ||
        !save_path(project, name, ".tmp", fresh, sizeof(fresh))) {
        fprintf(stderr, "[Opxium Save] The path to the saves folder is too long\n");
        return false;
    }
    if (!opx_save_file_make_dir(project)) return false;

    char* text = cJSON_Print(json);
    if (!text) return false;
    FILE* f = fopen(fresh, "wb");
    bool ok = f != NULL;
    if (f) {
        ok = fputs(text, f) >= 0 && fputc('\n', f) != EOF && opx_platform_flush(f);
        ok = (fclose(f) == 0) && ok;
    }
    cJSON_free(text);

    // Only a good file may become the backup, or a damaged one would replace the copy that saves us
    if (ok) {
        cJSON* old = read_json(path);
        if (old) {
            cJSON_Delete(old);
            ok = opx_platform_replace(path, backup);
        }
        ok = ok && opx_platform_replace(fresh, path);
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
           (opx_platform_changed(path) || opx_platform_changed(backup));
}

bool opx_save_file_delete(const OPXProject* project, const char* name) {
    char path[OPX_PATH_MAX];
    if (save_path(project, name, ".json", path, sizeof(path))) remove(path);
    if (save_path(project, name, ".bak", path, sizeof(path))) remove(path);
    if (save_path(project, name, ".png", path, sizeof(path))) remove(path);
    return !opx_save_file_exists(project, name);
}

// ── Save games ────────────────────────────────────────────────────────────────
// An OPXSave is the JSON object itself

static cJSON* as_json(const OPXSave* save) { return (cJSON*)(uintptr_t)save; }

bool opx_save_slot_ok(const char* slot) {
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

// ── Groups ────────────────────────────────────────────────────────────────────

OPXSave* opx_save_group(OPXSave* save, const char* name) {
    cJSON* there = (cJSON*)get_item(save, name);
    if (cJSON_IsObject(there)) return (OPXSave*)there;
    cJSON* fresh = cJSON_CreateObject();
    return set_item(save, name, fresh) ? (OPXSave*)fresh : NULL;
}

const OPXSave* opx_save_get_group(const OPXSave* save, const char* name) {
    const cJSON* item = get_item(save, name);
    return cJSON_IsObject(item) ? (const OPXSave*)item : NULL;
}

OPXSave* opx_save_add(OPXSave* save, const char* name) {
    cJSON* list = (cJSON*)get_item(save, name);
    if (!cJSON_IsArray(list)) {
        list = cJSON_CreateArray();
        if (!set_item(save, name, list)) return NULL;
    }
    cJSON* fresh = cJSON_CreateObject();
    if (fresh && cJSON_AddItemToArray(list, fresh)) return (OPXSave*)fresh;
    cJSON_Delete(fresh);
    return NULL;
}

int opx_save_count(const OPXSave* save, const char* list) {
    const cJSON* item = get_item(save, list);
    return cJSON_IsArray(item) ? cJSON_GetArraySize(item) : 0;
}

const OPXSave* opx_save_at(const OPXSave* save, const char* list, int index) {
    const cJSON* item = get_item(save, list);
    const cJSON* at = cJSON_IsArray(item) && index >= 0 ? cJSON_GetArrayItem(item, index) : NULL;
    return cJSON_IsObject(at) ? (const OPXSave*)at : NULL;
}

void opx_save_remove(OPXSave* save, const char* name) {
    if (save && name) cJSON_DeleteItemFromObjectCaseSensitive(as_json(save), name);
}

// ── Versions ──────────────────────────────────────────────────────────────────

#define VERSION_KEY "_version"
#define ABOUT_KEY OPX_SAVE_ABOUT

void opx_save_set_version(OPXSave* save, int version) { opx_save_set_number(save, VERSION_KEY, version); }
int  opx_save_version(const OPXSave* save) { return (int)opx_save_number(save, VERSION_KEY, 0); }

bool opx_save_upgrade(OPXSave* save, int version, OPXSaveStep step, void* data) {
    if (!save) return false;
    int now = opx_save_version(save);
    if (now > version) {
        fprintf(stderr, "[Opxium Save] This save is of version %d, and the game only knows %d\n", now, version);
        return false;
    }
    for (; now < version; now++) {
        if (step && !step(save, now, data)) return false;
        opx_save_set_version(save, now + 1);
    }
    return true;
}

// ── Slots ─────────────────────────────────────────────────────────────────────

bool opx_save_describe(OPXSave* save, const char* place, double secondsPlayed) {
    OPXSave* about = opx_save_group(save, ABOUT_KEY);
    return about && opx_save_set_string(about, "place", place ? place : "") && opx_save_set_number(about, "played", secondsPlayed) &&
           opx_save_set_number(about, "when", (double)time(NULL));
}

static int newest_first(const void* a, const void* b) {
    const OPXSaveSlot* x = a;
    const OPXSaveSlot* y = b;
    if (x->when != y->when) return x->when > y->when ? -1 : 1;
    return strcmp(x->slot, y->slot);
}

int opx_save_slots(const OPXProject* project, OPXSaveSlot* out, int most) {
    char dir[OPX_PATH_MAX];
    DIR* folder = save_dir(project, dir, sizeof(dir)) ? opendir(dir) : NULL;
    OPXSaveSlot* all = NULL;
    int count = 0;
    for (struct dirent* e; folder && (e = readdir(folder));) {
        const size_t length = strlen(e->d_name);
        if (length < 6 || length - 5 > 64 || strcmp(e->d_name + length - 5, ".json") != 0) continue;
        OPXSaveSlot one = {0};
        memcpy(one.slot, e->d_name, length - 5);
        cJSON* json = opx_save_file_read(project, one.slot);
        const OPXSave* about = opx_save_get_group((const OPXSave*)json, ABOUT_KEY);
        if (about) {
            snprintf(one.place, sizeof(one.place), "%s", opx_save_string(about, "place", ""));
            one.played = opx_save_number(about, "played", 0);
            one.when   = (int64_t)opx_save_number(about, "when", 0);
            OPXSaveSlot* grown = realloc(all, sizeof(OPXSaveSlot) * (size_t)(count + 1));
            if (grown) { all = grown; all[count++] = one; }
        }
        cJSON_Delete(json);
    }
    if (folder) closedir(folder);
    if (count > 1) qsort(all, (size_t)count, sizeof(OPXSaveSlot), newest_first);
    for (int i = 0; out && i < count && i < most; i++) out[i] = all[i];
    free(all);
    return count;
}

bool opx_save_write(const OPXProject* project, const char* slot, const OPXSave* save) {
    return save && opx_save_slot_ok(slot) && opx_save_file_write(project, slot, as_json(save));
}

OPXSave* opx_save_load(const OPXProject* project, const char* slot) {
    return opx_save_slot_ok(slot) ? (OPXSave*)opx_save_file_read(project, slot) : NULL;
}

bool opx_save_exists(const OPXProject* project, const char* slot) {
    return opx_save_slot_ok(slot) && opx_save_file_exists(project, slot);
}

bool opx_save_delete(const OPXProject* project, const char* slot) {
    return opx_save_slot_ok(slot) && opx_save_file_delete(project, slot);
}
