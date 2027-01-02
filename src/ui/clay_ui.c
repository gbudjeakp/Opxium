#define CLAY_IMPLEMENTATION
#include <clay.h>

#include "opxium/clay_ui.h"
#include "opxium/widgets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE_HEIGHT  1.25f
#define OVERLAYS_MAX 8
#define SCROLL_SPEED 3.0f   // Clay makes ten pixels of one

static Clay_Dimensions measure_text(Clay_StringSlice text, Clay_TextElementConfig* config, void* userData) {
    const OPXUIRenderer* r = userData;
    float width = opx_fonts_width(&r->fonts, config->fontId, text.chars, text.length, (float)config->fontSize, (float)config->letterSpacing);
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

typedef struct { float c[4]; } Color;

// A colour with another laid over it; the alpha of `over` says how strongly
static Color blend(Clay_Color c, Clay_Color over) {
    float k = over.a / 255.0f;
    return (Color){{c.r + (over.r - c.r) * k, c.g + (over.g - c.g) * k, c.b + (over.b - c.b) * k, c.a}};
}

static void render_commands(OPXUIRenderer* r, Clay_RenderCommandArray cmds) {
    Clay_Color overlays[OVERLAYS_MAX] = {{0}};   // [0] is none
    int depth = 0;
    for (int32_t i = 0; i < cmds.length; i++) {
        Clay_RenderCommand* c = Clay_RenderCommandArray_Get(&cmds, i);
        const OPXRect box = {c->boundingBox.x, c->boundingBox.y, c->boundingBox.width, c->boundingBox.height};
        const Clay_Color over = overlays[depth < OVERLAYS_MAX ? depth : OVERLAYS_MAX - 1];

        switch (c->commandType) {
        case CLAY_RENDER_COMMAND_TYPE_RECTANGLE: {
            const Clay_RectangleRenderData* d = &c->renderData.rectangle;
            const float radii[4] = {d->cornerRadius.topLeft, d->cornerRadius.topRight, d->cornerRadius.bottomRight, d->cornerRadius.bottomLeft};
            opx_uirender_box(r, box, radii, blend(d->backgroundColor, over).c);
        } break;

        case CLAY_RENDER_COMMAND_TYPE_BORDER: {
            const Clay_BorderRenderData* d = &c->renderData.border;
            const float radii[4]  = {d->cornerRadius.topLeft, d->cornerRadius.topRight, d->cornerRadius.bottomRight, d->cornerRadius.bottomLeft};
            const float widths[4] = {d->width.left, d->width.right, d->width.top, d->width.bottom};
            opx_uirender_border(r, box, radii, widths, blend(d->color, over).c);
        } break;

        case CLAY_RENDER_COMMAND_TYPE_IMAGE: {
            const Clay_ImageRenderData* d = &c->renderData.image;
            const float radii[4] = {d->cornerRadius.topLeft, d->cornerRadius.topRight, d->cornerRadius.bottomRight, d->cornerRadius.bottomLeft};
            // Its backgroundColor has been drawn already, as a box behind it
            opx_uirender_picture(r, d->imageData, box, radii, (float[4]){over.r, over.g, over.b, over.a});
        } break;

        case CLAY_RENDER_COMMAND_TYPE_TEXT: {
            const Clay_TextRenderData* d = &c->renderData.text;
            float size = (float)d->fontSize;
            opx_uirender_text_font(r, d->fontId, box.x, box.y + (box.h - size) * 0.5f, size, (float)d->letterSpacing, d->stringContents.chars,
                              d->stringContents.length, blend(d->textColor, over).c);
        } break;

        case CLAY_RENDER_COMMAND_TYPE_CUSTOM: {
            const struct { OPXUIDrawFn draw; const void* data; } *custom = c->renderData.custom.customData;
            if (custom && custom->draw) custom->draw(r, box, custom->data);
        } break;

        case CLAY_RENDER_COMMAND_TYPE_SCISSOR_START: opx_uirender_clip_push(r, box); break;
        case CLAY_RENDER_COMMAND_TYPE_SCISSOR_END:   opx_uirender_clip_pop(r); break;

        case CLAY_RENDER_COMMAND_TYPE_OVERLAY_COLOR_START:
            if (++depth < OVERLAYS_MAX) overlays[depth] = c->renderData.overlayColor.color;
            break;
        case CLAY_RENDER_COMMAND_TYPE_OVERLAY_COLOR_END:
            if (depth > 0) depth--;
            break;

        default: break;
        }
    }
}

// The wheel moves a list at once; Clay would only notice a frame later that it went past the end
static void stay_inside(void) {
    Clay_Context* context = Clay_GetCurrentContext();
    for (int32_t i = 0; i < context->scrollContainerDatas.length; i++) {
        Clay__ScrollContainerDataInternal* s = Clay__ScrollContainerDataInternalArray_Get(&context->scrollContainerDatas, i);
        if (!s->layoutElement) continue;
        float mostX = CLAY__MAX(s->contentSize.width - s->layoutElement->dimensions.width, 0);
        float mostY = CLAY__MAX(s->contentSize.height - s->layoutElement->dimensions.height, 0);
        s->scrollPosition.x = CLAY__MIN(CLAY__MAX(s->scrollPosition.x, -mostX), 0);
        s->scrollPosition.y = CLAY__MIN(CLAY__MAX(s->scrollPosition.y, -mostY), 0);
    }
}

void opx_clay_ui_begin(OPXClayUI* ui, const OPXUIInput* input, float width, float height, float deltaTime) {
    ui->pictureCount = ui->customCount = 0;
    Clay_SetLayoutDimensions((Clay_Dimensions){width, height});
    Clay_SetPointerState((Clay_Vector2){input->mouseX, input->mouseY}, input->mouseDown);
    Clay_UpdateScrollContainers(false, (Clay_Vector2){0, input->scroll * SCROLL_SPEED}, deltaTime);
    stay_inside();
    Clay_BeginLayout();
    opx_widgets_begin(input, ui->keyboard, ui, width, height, deltaTime);
}

void opx_clay_ui_end(OPXClayUI* ui, float deltaTime) {
    opx_widgets_end(deltaTime);
    Clay_RenderCommandArray cmds = Clay_EndLayout(deltaTime);
    render_commands(ui->renderer, cmds);
}

void* opx_ui_picture(OPXClayUI* ui, OPXUIPicture picture) {
    static OPXUIPicture nothing = {.texture = {UINT32_MAX}};
    if (ui->pictureCount == OPX_UI_MAX_PICTURES) return &nothing;
    ui->pictures[ui->pictureCount] = picture;
    return &ui->pictures[ui->pictureCount++];
}

void* opx_ui_custom(OPXClayUI* ui, OPXUIDrawFn draw, const void* data) {
    if (ui->customCount == OPX_UI_MAX_CUSTOM) return NULL;
    ui->custom[ui->customCount].draw = draw;
    ui->custom[ui->customCount].data = data;
    return &ui->custom[ui->customCount++];
}

OPXUIPicture opx_ui_art(const OPXArtPlayer* player) {
    if (!player || !player->art) return (OPXUIPicture){.texture = OPX_INVALID_TEXTURE};
    OPXSpriteDraw s = opx_art_sprite(player, 0, 0, 1);
    return (OPXUIPicture){.texture = s.texture, .src = s.src};
}

void opx_clay_ui_fonts_changed(OPXClayUI* ui) {
    if (ui->memory) Clay_ResetMeasureTextCache();
}
