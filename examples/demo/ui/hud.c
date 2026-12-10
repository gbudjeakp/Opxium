#include "ui/hud.h"
#include "scripts/demo.h"
#include <clay.h>
#include <stdio.h>
#include <string.h>

#define FONT_TITLE 30
#define FONT_BODY  18

static const Clay_Color COLOR_PANEL     = {30, 30, 46, 235};
static const Clay_Color COLOR_BORDER    = {88, 91, 112, 255};
static const Clay_Color COLOR_TEXT      = {205, 214, 244, 255};
static const Clay_Color COLOR_MUTED     = {147, 153, 178, 255};
static const Clay_Color COLOR_BUTTON    = {69, 71, 90, 255};
static const Clay_Color COLOR_BUTTON_HI = {116, 199, 236, 255};
static const Clay_Color COLOR_TRACK     = {49, 50, 68, 255};
static const Clay_Color COLOR_FILL      = {137, 180, 250, 255};

static Clay_String dyn_string(const char* s) {
    return (Clay_String){.isStaticallyAllocated = false, .length = (int32_t)strlen(s), .chars = s};
}

void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    DemoState* state = userData;

    // Interaction uses last frame's layout
    Clay_ElementId buttonId = CLAY_ID("PlayButton");
    Clay_ElementId trackId  = CLAY_ID("VolumeTrack");

    if (input->mouseClicked && Clay_PointerOver(buttonId))
        opx_sound_play(engine->audio, state->beep);
    if (input->mouseClicked && Clay_PointerOver(trackId)) state->draggingVolume = true;
    if (!input->mouseDown) state->draggingVolume = false;

    if (state->draggingVolume) {
        Clay_ElementData track = Clay_GetElementData(trackId);
        if (track.found && track.boundingBox.width > 0.0f) {
            float v = (input->mouseX - track.boundingBox.x) / track.boundingBox.width;
            v = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
            if (v != state->volume) {
                state->volume = v;
                opx_audio_set_master_volume(engine->audio, v);
            }
        }
    }

    if (dt > 0.0f) state->fps = state->fps * 0.9f + (1.0f / dt) * 0.1f;

    // Strings must outlive the frame's render pass
    static char fpsText[48], volumeText[32];
    snprintf(fpsText, sizeof(fpsText), "FPS: %.0f", state->fps);
    snprintf(volumeText, sizeof(volumeText), "Volume: %d%%", (int)(state->volume * 100.0f + 0.5f));

    bool buttonHot = Clay_PointerOver(buttonId);
    Clay_Color buttonColor = buttonHot ? (input->mouseDown ? COLOR_FILL : COLOR_BUTTON_HI) : COLOR_BUTTON;
    Clay_Color buttonText  = buttonHot ? (Clay_Color){17, 17, 27, 255} : COLOR_TEXT;

    CLAY(CLAY_ID("Root"), {
        .layout = {
            .sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)},
            .padding = CLAY_PADDING_ALL(24),
        },
    }) {
        CLAY(CLAY_ID("Panel"), {
            .layout = {
                .sizing = {CLAY_SIZING_FIXED(300), CLAY_SIZING_FIT(0)},
                .padding = CLAY_PADDING_ALL(20),
                .childGap = 14,
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
            },
            .backgroundColor = COLOR_PANEL,
            .border = {.color = COLOR_BORDER, .width = CLAY_BORDER_OUTSIDE(2)},
        }) {
            CLAY_TEXT(CLAY_STRING("Opxium Engine"),
                      CLAY_TEXT_CONFIG({.fontSize = FONT_TITLE, .textColor = COLOR_TEXT}));
            CLAY_TEXT(CLAY_STRING("Space: sound   Esc: quit"),
                      CLAY_TEXT_CONFIG({.fontSize = FONT_BODY, .textColor = COLOR_MUTED}));
            CLAY_TEXT(dyn_string(fpsText),
                      CLAY_TEXT_CONFIG({.fontSize = FONT_BODY, .textColor = COLOR_TEXT}));

            CLAY(buttonId, {
                .layout = {
                    .sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0)},
                    .padding = {16, 16, 10, 10},
                    .childAlignment = {.x = CLAY_ALIGN_X_CENTER},
                },
                .backgroundColor = buttonColor,
            }) {
                CLAY_TEXT(CLAY_STRING("Play Sound"),
                          CLAY_TEXT_CONFIG({.fontSize = FONT_BODY, .textColor = buttonText}));
            }

            CLAY_TEXT(dyn_string(volumeText),
                      CLAY_TEXT_CONFIG({.fontSize = FONT_BODY, .textColor = COLOR_TEXT}));
            CLAY(trackId, {
                .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(16)}},
                .backgroundColor = COLOR_TRACK,
            }) {
                CLAY(CLAY_ID("VolumeFill"), {
                    .layout = {.sizing = {CLAY_SIZING_PERCENT(state->volume), CLAY_SIZING_GROW(0)}},
                    .backgroundColor = COLOR_FILL,
                }) {}
            }
        }
    }
}
