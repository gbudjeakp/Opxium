#define CLAY_IMPLEMENTATION
#include "../../vendor/clay.h"

#include "opxium/clay_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FONT_TITLE   30
#define FONT_BODY    18
#define LINE_HEIGHT  1.25f

static const Clay_Color COLOR_PANEL     = {30, 30, 46, 235};
static const Clay_Color COLOR_BORDER    = {88, 91, 112, 255};
static const Clay_Color COLOR_TEXT      = {205, 214, 244, 255};
static const Clay_Color COLOR_MUTED     = {147, 153, 178, 255};
static const Clay_Color COLOR_BUTTON    = {69, 71, 90, 255};
static const Clay_Color COLOR_BUTTON_HI = {116, 199, 236, 255};
static const Clay_Color COLOR_TRACK     = {49, 50, 68, 255};
static const Clay_Color COLOR_FILL      = {137, 180, 250, 255};

static Clay_Dimensions measure_text(Clay_StringSlice text, Clay_TextElementConfig* config, void* userData) {
    const OPXUIRenderer* r = userData;
    float width = opx_uirender_text_width(r, text.chars, text.length, (float)config->fontSize);
    width += (float)config->letterSpacing * (float)text.length;
    return (Clay_Dimensions){width, (float)config->fontSize * LINE_HEIGHT};
}

static void on_clay_error(Clay_ErrorData error) {
    fprintf(stderr, "[Opxium UI] Clay error: %.*s\n", (int)error.errorText.length, error.errorText.chars);
}

static Clay_String dyn_string(const char* s) {
    return (Clay_String){.isStaticallyAllocated = false, .length = (int32_t)strlen(s), .chars = s};
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

bool opx_clay_ui_init(OPXClayUI* ui, OPXUIRenderer* renderer, float width, float height) {
    memset(ui, 0, sizeof(*ui));
    ui->renderer = renderer;
    ui->volume   = 0.7f;

    uint32_t size = Clay_MinMemorySize();
    ui->memory = malloc(size);
    if (!ui->memory) return false;

    Clay_Arena arena = Clay_CreateArenaWithCapacityAndMemory(size, ui->memory);
    Clay_Initialize(arena, (Clay_Dimensions){width, height}, (Clay_ErrorHandler){on_clay_error, NULL});
    Clay_SetMeasureTextFunction(measure_text, renderer);
    return true;
}

void opx_clay_ui_destroy(OPXClayUI* ui) {
    free(ui->memory);
    ui->memory = NULL;
}

// ── Rendering of Clay commands ────────────────────────────────────────────────

static void render_commands(OPXUIRenderer* r, Clay_RenderCommandArray cmds) {
    for (int32_t i = 0; i < cmds.length; i++) {
        Clay_RenderCommand* c = Clay_RenderCommandArray_Get(&cmds, i);
        Clay_BoundingBox b = c->boundingBox;

        switch (c->commandType) {
        case CLAY_RENDER_COMMAND_TYPE_RECTANGLE: {
            Clay_Color col = c->renderData.rectangle.backgroundColor;
            opx_uirender_rect(r, b.x, b.y, b.width, b.height, col.r, col.g, col.b, col.a);
        } break;

        case CLAY_RENDER_COMMAND_TYPE_BORDER: {
            Clay_BorderRenderData bd = c->renderData.border;
            Clay_Color col = bd.color;
            opx_uirender_rect(r, b.x, b.y, bd.width.left, b.height, col.r, col.g, col.b, col.a);
            opx_uirender_rect(r, b.x + b.width - bd.width.right, b.y, bd.width.right, b.height,
                              col.r, col.g, col.b, col.a);
            opx_uirender_rect(r, b.x, b.y, b.width, bd.width.top, col.r, col.g, col.b, col.a);
            opx_uirender_rect(r, b.x, b.y + b.height - bd.width.bottom, b.width, bd.width.bottom,
                              col.r, col.g, col.b, col.a);
        } break;

        case CLAY_RENDER_COMMAND_TYPE_TEXT: {
            Clay_TextRenderData t = c->renderData.text;
            float fontSize = (float)t.fontSize;
            float y = b.y + (b.height - fontSize) * 0.5f;
            opx_uirender_text(r, b.x, y, fontSize, t.stringContents.chars, t.stringContents.length,
                              t.textColor.r, t.textColor.g, t.textColor.b, t.textColor.a);
        } break;

        default: break;
        }
    }
}

// ── Frame ─────────────────────────────────────────────────────────────────────

OPXClayUIEvents opx_clay_ui_frame(OPXClayUI* ui, const OPXUIInput* input,
                                  float width, float height, float deltaTime) {
    OPXClayUIEvents events = {0};
    events.volume = ui->volume;

    Clay_SetLayoutDimensions((Clay_Dimensions){width, height});
    Clay_SetPointerState((Clay_Vector2){input->mouseX, input->mouseY}, input->mouseDown);

    Clay_ElementId buttonId = CLAY_ID("PlayButton");
    Clay_ElementId trackId  = CLAY_ID("VolumeTrack");

    // Interaction uses last frame's layout
    if (input->mouseClicked && Clay_PointerOver(buttonId)) events.playSound = true;
    if (input->mouseClicked && Clay_PointerOver(trackId)) ui->draggingVolume = true;
    if (!input->mouseDown) ui->draggingVolume = false;

    if (ui->draggingVolume) {
        Clay_ElementData track = Clay_GetElementData(trackId);
        if (track.found && track.boundingBox.width > 0.0f) {
            float v = (input->mouseX - track.boundingBox.x) / track.boundingBox.width;
            v = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
            if (v != ui->volume) {
                ui->volume = v;
                events.volumeChanged = true;
                events.volume = v;
            }
        }
    }

    if (deltaTime > 0.0f) ui->fps = ui->fps * 0.9f + (1.0f / deltaTime) * 0.1f;
    snprintf(ui->fpsText, sizeof(ui->fpsText), "FPS: %.0f", ui->fps);
    snprintf(ui->volumeText, sizeof(ui->volumeText), "Volume: %d%%", (int)(ui->volume * 100.0f + 0.5f));

    const float trackWidth = 260.0f;
    Clay_Color buttonColor = Clay_PointerOver(buttonId)
        ? (input->mouseDown ? COLOR_FILL : COLOR_BUTTON_HI) : COLOR_BUTTON;
    Clay_Color buttonText = Clay_PointerOver(buttonId) ? (Clay_Color){17, 17, 27, 255} : COLOR_TEXT;

    Clay_BeginLayout();

    CLAY(CLAY_ID("Root"), {
        .layout = {
            .sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)},
            .padding = CLAY_PADDING_ALL(24),
        },
    }) {
        CLAY(CLAY_ID("Panel"), {
            .layout = {
                .sizing = {CLAY_SIZING_FIXED(trackWidth + 40), CLAY_SIZING_FIT(0)},
                .padding = CLAY_PADDING_ALL(20),
                .childGap = 14,
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
            },
            .backgroundColor = COLOR_PANEL,
            .border = {.color = COLOR_BORDER, .width = CLAY_BORDER_OUTSIDE(2)},
        }) {
            CLAY_TEXT(CLAY_STRING("Opxium Engine"),
                      CLAY_TEXT_CONFIG({.fontSize = FONT_TITLE, .textColor = COLOR_TEXT}));
            CLAY_TEXT(CLAY_STRING("Vulkan + Clay UI + miniaudio"),
                      CLAY_TEXT_CONFIG({.fontSize = FONT_BODY, .textColor = COLOR_MUTED}));
            CLAY_TEXT(dyn_string(ui->fpsText),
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

            CLAY_TEXT(dyn_string(ui->volumeText),
                      CLAY_TEXT_CONFIG({.fontSize = FONT_BODY, .textColor = COLOR_TEXT}));
            CLAY(trackId, {
                .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(16)}},
                .backgroundColor = COLOR_TRACK,
            }) {
                CLAY(CLAY_ID("VolumeFill"), {
                    .layout = {.sizing = {CLAY_SIZING_PERCENT(ui->volume), CLAY_SIZING_GROW(0)}},
                    .backgroundColor = COLOR_FILL,
                }) {}
            }
        }
    }

    Clay_RenderCommandArray cmds = Clay_EndLayout(deltaTime);
    render_commands(ui->renderer, cmds);
    return events;
}
