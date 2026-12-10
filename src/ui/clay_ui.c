#define CLAY_IMPLEMENTATION
#include "../../vendor/clay.h"

#include "opxium/clay_ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE_HEIGHT 1.25f

static Clay_Dimensions measure_text(Clay_StringSlice text, Clay_TextElementConfig* config, void* userData) {
    const OPXUIRenderer* r = userData;
    float width = opx_uirender_text_width(r, text.chars, text.length, (float)config->fontSize);
    width += (float)config->letterSpacing * (float)text.length;
    return (Clay_Dimensions){width, (float)config->fontSize * LINE_HEIGHT};
}

static void on_clay_error(Clay_ErrorData error) {
    fprintf(stderr, "[Opxium UI] Clay error: %.*s\n", (int)error.errorText.length, error.errorText.chars);
}

bool opx_clay_ui_init(OPXClayUI* ui, OPXUIRenderer* renderer, float width, float height) {
    memset(ui, 0, sizeof(*ui));
    ui->renderer = renderer;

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

void opx_clay_ui_begin(OPXClayUI* ui, const OPXUIInput* input, float width, float height) {
    (void)ui;
    Clay_SetLayoutDimensions((Clay_Dimensions){width, height});
    Clay_SetPointerState((Clay_Vector2){input->mouseX, input->mouseY}, input->mouseDown);
    Clay_BeginLayout();
}

void opx_clay_ui_end(OPXClayUI* ui, float deltaTime) {
    Clay_RenderCommandArray cmds = Clay_EndLayout(deltaTime);
    render_commands(ui->renderer, cmds);
}
