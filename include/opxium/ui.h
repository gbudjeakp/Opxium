#ifndef OPXIUM_UI_H
#define OPXIUM_UI_H

#include "math.h"
#include <stdbool.h>
#include <stdint.h>

// What the UI is given each frame. The engine fills it in from the mouse, the keyboard and the
// first gamepad. Ready-made controls are in widgets.h; layouts of your own in clay_ui.h.

typedef struct {
    float mouseX, mouseY;
    bool  mouseDown;       // left button
    bool  mouseClicked;    // pressed this frame
    bool  mouseReleased;   // released this frame
    float scroll;          // mouse wheel this frame; up is positive

    // Moving between controls without the mouse, each true on the frame it is pressed: the arrow
    // keys, Enter and Escape; or a gamepad's d-pad, A and B
    bool  navUp, navDown, navLeft, navRight;
    bool  navAccept, navBack;
} OPXUIInput;

#endif // OPXIUM_UI_H
