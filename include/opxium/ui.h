#ifndef OPXIUM_UI_H
#define OPXIUM_UI_H

#include "math.h"
#include <stdbool.h>
#include <stdint.h>

// ── Draw primitives (queued for the renderer) ─────────────────────────────────

typedef struct { float r, g, b, a; } OPXColor;

#define OPX_COLOR(r,g,b,a)    ((OPXColor){r,g,b,a})
#define OPX_COLOR_WHITE       OPX_COLOR(1,1,1,1)
#define OPX_COLOR_BLACK       OPX_COLOR(0,0,0,1)
#define OPX_COLOR_RED         OPX_COLOR(1,0,0,1)
#define OPX_COLOR_GREEN       OPX_COLOR(0,1,0,1)
#define OPX_COLOR_BLUE        OPX_COLOR(0,0,1,1)
#define OPX_COLOR_TRANSPARENT OPX_COLOR(0,0,0,0)

typedef enum {
    OPX_DRAW_RECT,
    OPX_DRAW_TEXT,
} OPXDrawCmdType;

typedef struct {
    OPXDrawCmdType type;
    union {
        struct { float x, y, w, h; OPXColor color; }      rect;
        struct { float x, y; OPXColor color; char text[128]; } text;
    };
} OPXDrawCmd;

#define OPX_MAX_DRAW_CMDS 2048

// ── Input state ───────────────────────────────────────────────────────────────

typedef struct {
    float mouseX, mouseY;
    bool  mouseDown;       // left button
    bool  mouseClicked;    // pressed this frame
    bool  mouseReleased;   // released this frame
    float scroll;          // mouse wheel this frame; up is positive
} OPXUIInput;

// ── Layout cursor ─────────────────────────────────────────────────────────────

typedef struct {
    float x, y;
    float padX, padY;
    float rowHeight;
} OPXUICursor;

// ── Context ───────────────────────────────────────────────────────────────────

typedef struct {
    OPXDrawCmd   drawCmds[OPX_MAX_DRAW_CMDS];
    uint32_t     drawCmdCount;

    OPXUIInput   input;
    OPXUICursor  cursor;

    uint64_t     hotItem;    // widget under cursor
    uint64_t     activeItem; // widget being interacted with

    int          screenWidth;
    int          screenHeight;
} OPXUIContext;

// ── Lifecycle ─────────────────────────────────────────────────────────────────

void opx_ui_init(OPXUIContext* ctx, int screenWidth, int screenHeight);
void opx_ui_begin_frame(OPXUIContext* ctx, OPXUIInput* input); // call before widgets
void opx_ui_end_frame(OPXUIContext* ctx);                       // call after all widgets

// ── Layout ────────────────────────────────────────────────────────────────────

void opx_ui_set_cursor(OPXUIContext* ctx, float x, float y);
void opx_ui_same_line(OPXUIContext* ctx); // next widget on same line
void opx_ui_spacing(OPXUIContext* ctx, float px);

// ── Widgets ───────────────────────────────────────────────────────────────────

// Returns true if clicked this frame
bool opx_ui_button(OPXUIContext* ctx, const char* label, float w, float h);

// Returns true if value changed
bool opx_ui_checkbox(OPXUIContext* ctx, const char* label, bool* value);
bool opx_ui_slider(OPXUIContext* ctx, const char* label, float* value, float min, float max, float w);

void opx_ui_label(OPXUIContext* ctx, const char* text);
void opx_ui_label_color(OPXUIContext* ctx, const char* text, OPXColor color);

// Panel — call begin/end around widgets to group them
void opx_ui_panel_begin(OPXUIContext* ctx, const char* title, float x, float y, float w, float h);
void opx_ui_panel_end(OPXUIContext* ctx);

// ── Draw command access (for the renderer) ────────────────────────────────────

const OPXDrawCmd* opx_ui_get_draw_cmds(OPXUIContext* ctx, uint32_t* outCount);

#endif // OPXIUM_UI_H
