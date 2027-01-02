#include "opxium/mods.h"
#include "opxium/save.h"
#include "cJSON.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SLOT "mods"   // which are off

bool opx_mods_folder(const OPXProject* project, char* out, size_t capacity) {
    const int n = snprintf(out, capacity, "%s/mods", project->shared && project->saves[0] ? project->saves : project->root);
    return n > 0 && (size_t)n < capacity;
}

static void read_about(const char* folder, OPXMod* mod) {
    char path[OPX_PATH_MAX + 300], text[4096];
    snprintf(path, sizeof(path), "%s/%s/mod.json", folder, mod->name);
    snprintf(mod->title, sizeof(mod->title), "%s", mod->name);
    FILE* f = fopen(path, "rb");
    if (!f) return;
    text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
    fclose(f);
    cJSON* json = cJSON_Parse(text);
    if (!json) fprintf(stderr, "[Opxium Mods] %s is not valid JSON\n", path);
    const struct { const char* name; char* to; size_t size; } FIELDS[] = {
        {"title", mod->title, sizeof(mod->title)}, {"author", mod->author, sizeof(mod->author)}, {"about", mod->about, sizeof(mod->about)}};
    for (int i = 0; i < 3; i++) {
        const cJSON* v = cJSON_GetObjectItemCaseSensitive(json, FIELDS[i].name);
        if (cJSON_IsString(v)) snprintf(FIELDS[i].to, FIELDS[i].size, "%s", v->valuestring);
    }
    cJSON_Delete(json);
}

static int by_name(const void* a, const void* b) { return strcmp(((const OPXMod*)a)->name, ((const OPXMod*)b)->name); }

int opx_mods_list(const OPXProject* project, OPXMod* out, int most) {
    char folder[OPX_PATH_MAX];
    DIR* dir = opx_mods_folder(project, folder, sizeof(folder)) ? opendir(folder) : NULL;
    if (!dir) return 0;
    OPXSave* off = opx_save_exists(project, SLOT) ? opx_save_load(project, SLOT) : NULL;
    int count = 0;
    for (struct dirent* e; count < most && (e = readdir(dir));) {
        char path[OPX_PATH_MAX + 300];
        struct stat st;
        if (e->d_name[0] == '.' || strlen(e->d_name) >= OPX_MOD_NAME) continue;
        snprintf(path, sizeof(path), "%s/%s", folder, e->d_name);
        if (stat(path, &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        OPXMod* mod = &out[count++];
        memset(mod, 0, sizeof(*mod));
        snprintf(mod->name, sizeof(mod->name), "%s", e->d_name);
        mod->on = !opx_save_bool(off, mod->name, false);
        read_about(folder, mod);
    }
    closedir(dir);
    opx_save_free(off);
    qsort(out, (size_t)count, sizeof(*out), by_name);
    return count;
}

void opx_mods_open(OPXProject* project) {
    OPXMod* all = malloc(sizeof(OPXMod) * 256);
    project->modCount = 0;
    const int count = all ? opx_mods_list(project, all, 256) : 0;
    for (int i = 0; i < count; i++) {
        if (!all[i].on) continue;
        if (project->modCount == OPX_MAX_MODS) {
            fprintf(stderr, "[Opxium Mods] Only the first %d are used\n", OPX_MAX_MODS);
            break;
        }
        snprintf(project->mods[project->modCount++], OPX_MOD_NAME, "%s", all[i].name);
        printf("[Opxium Mods] %s\n", all[i].title);
    }
    free(all);
}

bool opx_mod_turn(OPXProject* project, const char* name, bool on) {
    OPXSave* off = opx_save_exists(project, SLOT) ? opx_save_load(project, SLOT) : opx_save_new();
    if (!off) return false;
    if (on) opx_save_remove(off, name);
    else opx_save_set_bool(off, name, true);
    const bool ok = opx_save_write(project, SLOT, off);
    opx_save_free(off);
    if (ok) opx_mods_open(project);
    return ok;
}
