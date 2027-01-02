#ifndef OPXIUM_TOUCH_H
#define OPXIUM_TOUCH_H

#include "input.h"

// Fingers on a screen, or the mouse as one finger: taps, holding, swipes, dragging, two fingers that zoom,
// and a stick under the thumb. It only needs to be told where the fingers are. The engine's window does not
// report touches itself (GLFW has none; systems turn the first finger into the mouse), so for more than one
// finger feed it from your own code.
//
//   opx_touch_mouse(&touch, &engine->rawInput);                // or opx_touch_point for each finger
//   Vec2 go = opx_touch_stick(&touch, &stick, leftHalf, 60);   // before the update: its finger is no gesture
//   opx_touch_update(&touch, engine->realDeltaTime);
//   if (touch.tapped) shoot_at(touch.at);

#define OPX_TOUCH_FINGERS 10

typedef struct {
    struct { int id; bool down, was, taken, moved; Vec2 from, at, before; float age; } fingers[OPX_TOUCH_FINGERS];

    // What happened this frame
    bool  tapped, doubleTapped;
    bool  held;            // one finger stayed in its place for half a second; once
    Vec2  at;              // where that was
    Vec2  swipe;           // a quick stroke when the finger left: which way, in pixels; (0, 0) for none
    bool  dragging;
    Vec2  drag;            // how far the finger moved this frame, or the middle of two
    float zoom;            // how much further two fingers went apart: 1 for not
    Vec2  zoomAt;          // between them

    float sinceTap;
    Vec2  lastTap;
    bool  told;            // `held` has been said
    bool  many;            // there were two fingers since the first came down: no tap comes of it
} OPXTouch;

void opx_touch_point(OPXTouch* touch, int id, Vec2 at, bool down);   // id tells the fingers apart
void opx_touch_mouse(OPXTouch* touch, const OPXRawInput* raw);
void opx_touch_update(OPXTouch* touch, float dt);

// A stick that appears where a finger comes down in `area`. -1 to 1 both ways, at most 1 long; `reach` is how
// many pixels are all the way. Draw it at stick->middle and stick->thumb while stick->on.
typedef struct { bool on; int id; Vec2 middle, thumb; } OPXTouchStick;
Vec2 opx_touch_stick(OPXTouch* touch, OPXTouchStick* stick, OPXRect area, float reach);

#endif // OPXIUM_TOUCH_H
