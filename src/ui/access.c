#include "opxium/access.h"
#include "opxium/engine.h"
#include "opxium/translate.h"
#include "../core/platform.h"
#include "../core/save_file.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define FILE_NAME "_access"

static OPXAccess A = {.textScale = 1, .motion = 1};

OPXAccess* opx_access(void) { return &A; }

float opx_ui_motion(void) { return opx_clamp01(A.motion); }

static float limited(const cJSON* json, const char* name, float otherwise, float least, float most) {
    const cJSON* n = cJSON_GetObjectItemCaseSensitive(json, name);
    return cJSON_IsNumber(n) ? fminf(fmaxf((float)n->valuedouble, least), most) : otherwise;
}

void opx_access_load(OpxiumEngine* engine) {
    cJSON* json = opx_save_file_read(&engine->project, FILE_NAME);
    A.textScale = limited(json, "textScale", 1, 1, 2);
    A.motion    = limited(json, "motion", 1, 0, 1);
    A.colors    = (OPXColorHelp)limited(json, "colors", 0, 0, 3);
    A.noFlashes = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json, "noFlashes"));
    A.tapToHold = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json, "tapToHold"));
    A.speak     = cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json, "speak"));
    cJSON_Delete(json);
}

void opx_access_save(OpxiumEngine* engine) {
    cJSON* json = cJSON_CreateObject();
    cJSON_AddNumberToObject(json, "textScale", A.textScale);
    cJSON_AddNumberToObject(json, "motion", A.motion);
    cJSON_AddNumberToObject(json, "colors", A.colors);
    cJSON_AddBoolToObject(json, "noFlashes", A.noFlashes);
    cJSON_AddBoolToObject(json, "tapToHold", A.tapToHold);
    cJSON_AddBoolToObject(json, "speak", A.speak);
    opx_save_file_write(&engine->project, FILE_NAME, json);
    cJSON_Delete(json);
}

bool opx_ui_access(OpxiumEngine* engine) {
    const char* const COLORS[] = {opx_tr("Normal"), opx_tr("No red"), opx_tr("No green"), opx_tr("No blue")};
    static float scale = 0;   // while the slider moves the text keeps its size, or it would run from the mouse
    static float writeIn = 0;
    bool changed = false;
    if (scale == 0) scale = A.textScale;
    if (opx_ui_slider(opx_tr("Text size"), &scale, 1, 2)) writeIn = 0.5f;
    changed |= opx_ui_choice(opx_tr("Colours"), (int*)&A.colors, COLORS, 4);
    changed |= opx_ui_slider(opx_tr("Shaking"), &A.motion, 0, 1);
    changed |= opx_ui_toggle(opx_tr("No flashes"), &A.noFlashes);
    changed |= opx_ui_toggle(opx_tr("Tap instead of hold"), &A.tapToHold);
    changed |= opx_ui_toggle(opx_tr("Read menus aloud"), &A.speak);
    if (changed) writeIn = 0.5f;
    if (writeIn > 0) {   // not at every step of a slider
        writeIn -= engine->realDeltaTime;
        if (writeIn <= 0) {
            A.textScale = scale;
            opx_access_save(engine);
        }
    }
    return changed;
}

void opx_access_hold(OpxiumEngine* engine, const char* action) {
    for (int i = 0; i < engine->input.actionCount; i++)
        if (strcmp(engine->input.actions[i].name, action) == 0) { engine->input.actions[i].held = true; return; }
    fprintf(stderr, "[Opxium Access] No action called '%s' in input/controls.json\n", action);
}

void opx_access_say(const char* text) {
    if (A.speak && text && *text) opx_platform_say(text);
}

void opx_access_frame(OpxiumEngine* engine) {
    engine->input.tapToHold = A.tapToHold;
    if (A.colors == OPX_COLORS_NORMAL || !engine->spritesReady) return;
    static uint32_t shader;
    static bool tried;
    if (!tried) {
        char path[OPX_PATH_MAX];
        tried = true;
        if (opx_engine_resource_path("build/shaders/access.frag.spv", path, sizeof(path))) shader = opx_shader_load(&engine->sprites, path).id;
    }
    opx_screen_effect_all(engine, (OPXShaderHandle){shader}, (float[4]){(float)A.colors, 0, 0, 0});
}
