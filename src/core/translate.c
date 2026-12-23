#include "opxium/translate.h"
#include "opxium/engine.h"
#include "opxium/project.h"
#include "../../vendor/cJSON.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char* key;
    char* text;
} Entry;

static struct {
    Entry* entries;
    int    count, capacity;
    char   name[32];
    char   formatted[4][1024];   // opx_trf's answers, a few in turn so two can be used in one line
    int    nextFormatted;
} T;

static char* copy(const char* s) {
    size_t n = strlen(s) + 1;
    char* c = malloc(n);
    if (c) memcpy(c, s, n);
    return c;
}

static Entry* find(const char* key) {
    for (int i = 0; i < T.count; i++)
        if (strcmp(T.entries[i].key, key) == 0) return &T.entries[i];
    return NULL;
}

void opx_language_set(const char* key, const char* text) {
    if (!key || !text) return;
    Entry* e = find(key);
    if (e) {
        char* fresh = copy(text);
        if (!fresh) return;
        free(e->text);
        e->text = fresh;
        return;
    }
    if (T.count == T.capacity) {
        int bigger = T.capacity ? T.capacity * 2 : 64;
        Entry* grown = realloc(T.entries, sizeof(Entry) * (size_t)bigger);
        if (!grown) return;
        T.entries = grown;
        T.capacity = bigger;
    }
    char* k = copy(key);
    char* t = copy(text);
    if (!k || !t) { free(k); free(t); return; }
    T.entries[T.count++] = (Entry){k, t};
}

void opx_language_clear(void) {
    for (int i = 0; i < T.count; i++) { free(T.entries[i].key); free(T.entries[i].text); }
    free(T.entries);
    T.entries = NULL;
    T.count = T.capacity = 0;
    T.name[0] = '\0';
}

// Nested objects become dotted keys: {"menu": {"play": "Jouer"}} gives "menu.play"
static void add_object(const cJSON* object, const char* prefix) {
    for (const cJSON* item = object->child; item; item = item->next) {
        if (!item->string) continue;
        char key[256];
        snprintf(key, sizeof(key), "%s%s%s", prefix, prefix[0] ? "." : "", item->string);
        if (cJSON_IsString(item)) opx_language_set(key, item->valuestring);
        else if (cJSON_IsObject(item)) add_object(item, key);
    }
}

bool opx_language_text(const char* json) {
    cJSON* root = json ? cJSON_Parse(json) : NULL;
    if (!cJSON_IsObject(root)) {
        fprintf(stderr, "[Opxium Language] The text is not a JSON object of keys and words\n");
        cJSON_Delete(root);
        return false;
    }
    add_object(root, "");
    cJSON_Delete(root);
    return true;
}

bool opx_language_file(const char* path) {
    FILE* f = path ? fopen(path, "rb") : NULL;
    if (!f) {
        fprintf(stderr, "[Opxium Language] Cannot read %s\n", path ? path : "(no path)");
        return false;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* text = size >= 0 ? malloc((size_t)size + 1) : NULL;
    if (text) text[fread(text, 1, (size_t)size, f)] = '\0';
    fclose(f);
    bool ok = text && opx_language_text(text);
    free(text);
    return ok;
}

bool opx_language(OpxiumEngine* engine, const char* language) {
    char relative[128], path[OPX_PATH_MAX];
    if (!engine || !language) return false;
    snprintf(relative, sizeof(relative), "lang/%s.json", language);
    if (!opx_project_resolve(&engine->project, OPX_DIR_ASSETS, relative, path, sizeof(path))) return false;
    if (!opx_language_file(path)) return false;
    snprintf(T.name, sizeof(T.name), "%s", language);
    return true;
}

const char* opx_language_name(void) { return T.name; }

const char* opx_tr(const char* key) {
    if (!key) return "";
    const Entry* e = find(key);
    return e ? e->text : key;
}

bool opx_tr_has(const char* key) { return key && find(key) != NULL; }

const char* opx_trf_(const char* key, ...) {
    const char* words[10] = {0};
    int count = 0;
    const char* pattern = opx_tr(key);
    va_list args;   // the words, until the NULL the macro adds
    va_start(args, key);
    for (const char* w = va_arg(args, const char*); w && count < 10; w = va_arg(args, const char*)) words[count++] = w;
    va_end(args);

    char* out = T.formatted[T.nextFormatted];
    T.nextFormatted = (T.nextFormatted + 1) % 4;
    size_t n = 0, cap = sizeof(T.formatted[0]);
    for (const char* p = pattern; *p && n + 1 < cap;) {
        if (p[0] == '{' && p[1] >= '0' && p[1] <= '9' && p[2] == '}') {
            int i = p[1] - '0';
            const char* w = i < count ? words[i] : "";
            for (; *w && n + 1 < cap; w++) out[n++] = *w;
            p += 3;
        } else {
            out[n++] = *p++;
        }
    }
    out[n] = '\0';
    return out;
}
