#ifndef OPXIUM_CLAY_UI_H
#define OPXIUM_CLAY_UI_H

#include "ui.h"
#include "ui_renderer.h"

// Demo/HUD layout built with Clay and drawn through OPXUIRenderer
typedef struct {
    void*          memory;
    OPXUIRenderer* renderer;
    bool           draggingVolume;
    float          volume;     // [0..1]
    float          fps;
    char           fpsText[48];
    char           volumeText[32];
} OPXClayUI;

typedef struct {
    bool  playSound;      // button clicked this frame
    bool  volumeChanged;
    float volume;
} OPXClayUIEvents;

bool opx_clay_ui_init(OPXClayUI* ui, OPXUIRenderer* renderer, float width, float height);
void opx_clay_ui_destroy(OPXClayUI* ui);

// Lays out the UI and submits draw commands to the renderer (call after opx_uirender_begin)
OPXClayUIEvents opx_clay_ui_frame(OPXClayUI* ui, const OPXUIInput* input,
                                  float width, float height, float deltaTime);

#endif // OPXIUM_CLAY_UI_H
