#define _POSIX_C_SOURCE 200809L
#define _DARWIN_C_SOURCE
#include "opxium/project.h"
#include "cJSON.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

#ifndef OPXIUM_ROOT_DEFAULT
#define OPXIUM_ROOT_DEFAULT "."
#endif

static char sharedEngine[OPX_PATH_MAX];   // the engine inside a packed game

static const char* const DIR_NAMES[OPX_DIR_COUNT] = {
    "assets", "audio", "input", "scenes", "scripts", "ui", "config",
};

const char* opx_project_dir_name(OPXProjectDir dir) {
    return dir >= 0 && dir < OPX_DIR_COUNT ? DIR_NAMES[dir] : "";
}

static bool is_directory(const char* path) {
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static bool join_path(char* out, size_t capacity, const char* a, const char* b, const char* c) {
    int n = snprintf(out, capacity, "%s%s%s%s%s", a, b && *b ? "/" : "", b ? b : "",
                     c && *c ? "/" : "", c ? c : "");
    return n >= 0 && (size_t)n < capacity;
}

// ── Packed games ──────────────────────────────────────────────────────────────

static bool program_path(char* out, size_t capacity) {
#ifdef __APPLE__
    char path[OPX_PATH_MAX], real[PATH_MAX];
    uint32_t size = sizeof(path);
    if (_NSGetExecutablePath(path, &size) != 0 || !realpath(path, real)) return false;
    return snprintf(out, capacity, "%s", real) < (int)capacity;
#else
    ssize_t n = readlink("/proc/self/exe", out, capacity);
    if (n <= 0 || (size_t)n >= capacity) return false;
    out[n] = '\0';
    return true;
#endif
}

bool opx_project_find_shared(char* out, size_t capacity) {
    char program[OPX_PATH_MAX], mark[OPX_PATH_MAX];
    if (!program_path(program, sizeof(program))) return false;
    char* slash = strrchr(program, '/');
    if (!slash) return false;
    *slash = '\0';
    static const char* const PLACES[] = {"../Resources/game", "game"};   // in a Mac app, and next to the program
    for (int i = 0; i < 2; i++) {
        struct stat st;
        if (join_path(out, capacity, program, PLACES[i], NULL) && join_path(mark, sizeof(mark), out, OPX_SHARED_MARK, NULL) &&
            stat(mark, &st) == 0)
            return true;
    }
    return false;
}

// Reads the mark, if there is one, and works out where this player's saves go
static void open_shared(OPXProject* project) {
    char mark[OPX_PATH_MAX], name[128] = "";
    if (!join_path(mark, sizeof(mark), project->root, OPX_SHARED_MARK, NULL)) return;
    FILE* f = fopen(mark, "r");
    if (!f) return;
    if (fgets(name, sizeof(name), f)) name[strcspn(name, "\r\n")] = '\0';
    fclose(f);
    project->shared = true;
    if (!join_path(sharedEngine, sizeof(sharedEngine), project->root, "engine", NULL)) sharedEngine[0] = '\0';

    const char* home = getenv("HOME");
    bool ok = home && *home && name[0] && name[0] != '.' && !strchr(name, '/');
#ifdef __APPLE__
    ok = ok && join_path(project->saves, sizeof(project->saves), home, "Library/Application Support", name);
#else
    const char* data = getenv("XDG_DATA_HOME");
    if (data && data[0] == '/') ok = ok && join_path(project->saves, sizeof(project->saves), data, name, NULL);
    else ok = ok && join_path(project->saves, sizeof(project->saves), home, ".local/share", name);
#endif
    if (!ok) {
        project->saves[0] = '\0';
        fprintf(stderr, "[Opxium Project] There is no place for saves: HOME is not set\n");
    }
}

// ── Opening ───────────────────────────────────────────────────────────────────

OpxiumResult opx_project_open(OPXProject* project, const char* root) {
    memset(project, 0, sizeof(*project));
    if (!root || !*root) root = ".";

    if (snprintf(project->root, sizeof(project->root), "%s", root) >= (int)sizeof(project->root)) {
        fprintf(stderr, "[Opxium Project] Project path is too long\n");
        return OPXIUM_ERROR_PROJECT_INVALID;
    }
    if (!is_directory(project->root)) {
        fprintf(stderr, "[Opxium Project] '%s' is not a directory\n", project->root);
        return OPXIUM_ERROR_PROJECT_INVALID;
    }

    open_shared(project);

    int missing = 0;
    for (int i = 0; !project->shared && i < OPX_DIR_COUNT; i++) {
        char path[OPX_PATH_MAX];
        if (!join_path(path, sizeof(path), project->root, DIR_NAMES[i], NULL) || !is_directory(path)) {
            fprintf(stderr, "[Opxium Project] Missing folder: %s/\n", DIR_NAMES[i]);
            missing++;
        }
    }
    if (missing) {
        fprintf(stderr,
                "[Opxium Project] '%s' does not follow the Opxium project layout (%d folder(s) missing).\n"
                "                 Create them, or start a new project with `make project <name>`.\n",
                project->root, missing);
        return OPXIUM_ERROR_PROJECT_INVALID;
    }
    return OPXIUM_SUCCESS;
}

static bool relative_path_is_safe(const char* rel) {
    if (rel[0] == '/' || strchr(rel, '\\') || (rel[0] && rel[1] == ':')) return false;
    const char* seg = rel;
    while (*seg) {
        const char* end = strchr(seg, '/');
        size_t len = end ? (size_t)(end - seg) : strlen(seg);
        if (len == 2 && seg[0] == '.' && seg[1] == '.') return false;
        if (!end) break;
        seg = end + 1;
    }
    return true;
}

bool opx_project_resolve(const OPXProject* project, OPXProjectDir dir, const char* relative,
                         char* out, size_t capacity) {
    if (!project || !out || capacity == 0 || dir < 0 || dir >= OPX_DIR_COUNT) return false;
    if (!relative) relative = "";
    if (!relative_path_is_safe(relative)) return false;

    char base[OPX_PATH_MAX];
    if (!join_path(base, sizeof(base), project->root, DIR_NAMES[dir], NULL)) return false;
    return join_path(out, capacity, base, relative, NULL);
}

bool opx_project_build_path(const OPXProject* project, const char* relative, char* out, size_t capacity) {
    if (!project || !relative || !relative_path_is_safe(relative)) return false;
    return join_path(out, capacity, project->root, "build", relative);
}

static char* read_whole_file(const char* path, size_t* outSize) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* data = size >= 0 ? malloc((size_t)size + 1) : NULL;
    if (data && fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        data = NULL;
    }
    fclose(f);
    if (data) {
        data[size] = '\0';
        if (outSize) *outSize = (size_t)size;
    }
    return data;
}

char* opx_project_read_file(const OPXProject* project, OPXProjectDir dir, const char* relative,
                            size_t* outSize) {
    char path[OPX_PATH_MAX];
    if (!opx_project_resolve(project, dir, relative, path, sizeof(path))) return NULL;
    return read_whole_file(path, outSize);
}

static void read_config(OPXProject* project, OpxiumConfig* config) {
    char* text = opx_project_read_file(project, OPX_DIR_CONFIG, "game.json", NULL);
    if (!text) return;

    cJSON* json = cJSON_Parse(text);
    free(text);
    if (!json) {
        fprintf(stderr, "[Opxium Project] config/game.json is not valid JSON; using defaults\n");
        return;
    }

    const cJSON* title = cJSON_GetObjectItemCaseSensitive(json, "title");
    const cJSON* width = cJSON_GetObjectItemCaseSensitive(json, "width");
    const cJSON* height = cJSON_GetObjectItemCaseSensitive(json, "height");
    const cJSON* validation = cJSON_GetObjectItemCaseSensitive(json, "validation");

    if (cJSON_IsString(title) && title->valuestring[0]) {
        snprintf(project->title, sizeof(project->title), "%s", title->valuestring);
        config->appName = project->title;
    }
    if (cJSON_IsNumber(width) && width->valuedouble >= 1) config->windowWidth = (int)width->valuedouble;
    if (cJSON_IsNumber(height) && height->valuedouble >= 1) config->windowHeight = (int)height->valuedouble;
    const cJSON* fullscreen = cJSON_GetObjectItemCaseSensitive(json, "fullscreen");
    if (cJSON_IsBool(fullscreen)) config->fullscreen = cJSON_IsTrue(fullscreen);
    const cJSON* hotReload = cJSON_GetObjectItemCaseSensitive(json, "hotReload");
    if (cJSON_IsBool(hotReload)) config->hotReload = cJSON_IsTrue(hotReload);
    if (cJSON_IsBool(validation)) config->enableValidation = cJSON_IsTrue(validation);

    cJSON_Delete(json);
}

void opx_project_load_config(OPXProject* project, OpxiumConfig* config) {
    read_config(project, config);
    if (project->shared) config->hotReload = config->enableValidation = false;   // tools for whoever makes the game
}

bool opx_engine_resource_path(const char* relative, char* out, size_t capacity) {
    if (!relative || !relative_path_is_safe(relative)) return false;
    const char* root = getenv("OPXIUM_ROOT");
    if (!root || !*root) root = sharedEngine[0] ? sharedEngine : OPXIUM_ROOT_DEFAULT;
    return join_path(out, capacity, root, relative, NULL);
}
