#ifndef OPXIUM_CLAY_UI_H
#define OPXIUM_CLAY_UI_H

#include "ui.h"
#include "ui_renderer.h"
#include "art.h"
#include "input.h"

// Clay plumbing: owns Clay's memory and draws its output through OPXUIRenderer. For ready-made
// buttons, sliders, panels and dialogs see widgets.h; this is for layouts of your own.
// Game UI layout lives in the project's ui/ folder; the engine calls it between begin and end.
//
// Besides boxes and text, elements can have round corners, borders, pictures and a clipped inside:
//
//   CLAY(CLAY_ID("Heart"), {.layout = {.sizing = {CLAY_SIZING_FIXED(32), CLAY_SIZING_FIXED(32)}},
//                           .image = {opx_ui_picture(&engine->clayUi, (OPXUIPicture){.texture = heart})}}) {}
//
//   CLAY(CLAY_ID("List"), {.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(200)},
//                                     .layoutDirection = CLAY_TOP_TO_BOTTOM},
//                          .cornerRadius = CLAY_CORNER_RADIUS(8),
//                          .clip = {.vertical = true, .childOffset = Clay_GetScrollOffset()}}) { ... }
//
// The mouse wheel scrolls the list that is under the mouse.

#define OPX_UI_MAX_PICTURES 1024
#define OPX_UI_MAX_CUSTOM   1024

// Draws an element itself: `box` is where it came to be, `data` what was given to opx_ui_custom
typedef void (*OPXUIDrawFn)(OPXUIRenderer* r, OPXRect box, const void* data);

typedef struct {
    void*          memory;
    OPXUIRenderer* renderer;
    OPXUIPicture   pictures[OPX_UI_MAX_PICTURES];   // of this frame
    int            pictureCount;
    struct { OPXUIDrawFn draw; const void* data; } custom[OPX_UI_MAX_CUSTOM];
    int            customCount;
    OPXInput*      keyboard;                        // for typing into text fields; may be NULL
} OPXClayUI;

// What Clay wants as an element's `.image`. Inside your ui function only: it lasts one frame.
// The element's backgroundColor shows behind the picture; `tint` colours the picture itself.
void* opx_ui_picture(OPXClayUI* ui, OPXUIPicture picture);

// What Clay wants as `.custom = {.customData = ...}`: an element that `draw` draws, with the opx_uirender_
// functions of ui_renderer.h (a minimap, a graph). Inside your ui function only; data has to last the frame.
void* opx_ui_custom(OPXClayUI* ui, OPXUIDrawFn draw, const void* data);

// The frame an animation shows now, to give to opx_ui_picture
OPXUIPicture opx_ui_art(const OPXArtPlayer* player);

// ── What the engine does with it ──────────────────────────────────────────────

bool opx_clay_ui_init(OPXClayUI* ui, OPXUIRenderer* renderer, float width, float height);
void opx_clay_ui_destroy(OPXClayUI* ui);

// Sets layout size, pointer and scrolling, then opens a Clay layout
void opx_clay_ui_begin(OPXClayUI* ui, const OPXUIInput* input, float width, float height, float deltaTime);

// Closes the layout and submits draw commands to the renderer
void opx_clay_ui_end(OPXClayUI* ui, float deltaTime);

// Text may have another width now
void opx_clay_ui_fonts_changed(OPXClayUI* ui);

#endif // OPXIUM_CLAY_UI_H
