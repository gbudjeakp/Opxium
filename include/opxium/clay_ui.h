#ifndef OPXIUM_CLAY_UI_H
#define OPXIUM_CLAY_UI_H

#include "ui.h"
#include "ui_renderer.h"

// Clay plumbing: owns Clay's memory and draws its output through OPXUIRenderer.
// Game UI layout lives in the project's ui/ folder; the engine calls it between begin and end.
typedef struct {
    void*          memory;
    OPXUIRenderer* renderer;
} OPXClayUI;

bool opx_clay_ui_init(OPXClayUI* ui, OPXUIRenderer* renderer, float width, float height);
void opx_clay_ui_destroy(OPXClayUI* ui);

// Sets layout size and pointer state, then opens a Clay layout
void opx_clay_ui_begin(OPXClayUI* ui, const OPXUIInput* input, float width, float height);

// Closes the layout and submits draw commands to the renderer
void opx_clay_ui_end(OPXClayUI* ui, float deltaTime);

#endif // OPXIUM_CLAY_UI_H
