#include "opxium/cloud.h"
#include "save_file.h"
#include "platform.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char* folder_read(const char* folder, const char* name, size_t* size, bool* failed) {
    char path[OPX_PATH_MAX * 2];
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    *failed = opx_platform_changed(folder) == 0;
    FILE* f = *failed ? NULL : fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long length = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* text = length >= 0 ? malloc((size_t)length + 1) : NULL;
    if (text && fread(text, 1, (size_t)length, f) != (size_t)length) { free(text); text = NULL; }
    fclose(f);
    if (!text) { *failed = true; return NULL; }
    text[length] = '\0';
    *size = (size_t)length;
    return text;
}

static bool folder_write(const char* folder, const char* name, const char* text, size_t size) {
    char path[OPX_PATH_MAX * 2], half[OPX_PATH_MAX * 2];
    snprintf(path, sizeof(path), "%s/%s", folder, name);
    snprintf(half, sizeof(half), "%s/%s.new", folder, name);
    FILE* f = opx_platform_make_dir(folder) ? fopen(half, "wb") : NULL;
    if (!f) return false;
    bool ok = fwrite(text, 1, size, f) == size && opx_platform_flush(f);
    ok = fclose(f) == 0 && ok;
    return ok && opx_platform_replace(half, path);
}

OPXCloud opx_cloud_folder(const char* path) {
    OPXCloud cloud = {0};
    snprintf(cloud.folder, sizeof(cloud.folder), "%s", path ? path : "");
    return cloud;
}

static double written(const cJSON* save) {
    OPXSave* s = (OPXSave*)save;   // see opx_save_group: a save is its JSON
    return opx_save_number(opx_save_get_group(s, OPX_SAVE_ABOUT), "when", 0);
}

OPXCloudResult opx_cloud_sync(const OPXProject* project, const OPXCloud* cloud, const char* slot) {
    char name[96];
    if (!slot || snprintf(name, sizeof(name), "%s.json", slot) >= (int)sizeof(name) || strpbrk(slot, "/\\.")) return OPX_CLOUD_FAILED;
    size_t size = 0;
    bool failed = false;
    char* text = cloud->folder[0] ? folder_read(cloud->folder, name, &size, &failed) : cloud->read(cloud->data, name, &size, &failed);
    if (failed && cloud->folder[0] && opx_platform_make_dir(cloud->folder)) failed = false;   // the first time
    if (failed) { free(text); return OPX_CLOUD_FAILED; }
    cJSON* theirs = text ? cJSON_ParseWithLength(text, size) : NULL;
    free(text);
    if (theirs && !cJSON_IsObject(theirs)) { cJSON_Delete(theirs); theirs = NULL; }   // damaged: as if it were not there
    cJSON* ours = opx_save_file_exists(project, slot) ? opx_save_file_read(project, slot) : NULL;

    OPXCloudResult result = OPX_CLOUD_SAME;
    const double a = ours ? written(ours) : -1, b = theirs ? written(theirs) : -1;
    if (ours && theirs && cJSON_Compare(ours, theirs, true)) {
        result = OPX_CLOUD_SAME;
    } else if (theirs && b > a) {
        result = opx_save_file_write(project, slot, theirs) ? OPX_CLOUD_RECEIVED : OPX_CLOUD_FAILED;
    } else if (ours) {
        char* out = cJSON_PrintUnformatted(ours);
        const bool ok = out && (cloud->folder[0] ? folder_write(cloud->folder, name, out, strlen(out)) : cloud->write(cloud->data, name, out, strlen(out)));
        cJSON_free(out);
        result = ok ? OPX_CLOUD_SENT : OPX_CLOUD_FAILED;
    }
    cJSON_Delete(ours);
    cJSON_Delete(theirs);
    return result;
}
