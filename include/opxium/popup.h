#ifndef OPXIUM_POPUP_H
#define OPXIUM_POPUP_H

#include "types.h"
#include "math.h"

// Words that float up from a place in the world and fade: damage, "Parried", "+5 wood". Once, when it
// happens; the engine moves and draws them, under the UI. At most 128 at a time; the oldest goes first.
//
//   opx_popup(engine, foe.head, "12", NULL);
//   opx_popup(engine, hero.head, "Parried", &(OPXPopupStyle){.color = 0x66E0FF, .size = 28});

typedef struct {
    uint32_t color;      // 0xRRGGBB; 0 = white
    float    size;       // of the letters, in screen pixels; 0 = 20
    float    seconds;    // 0 = 0.8
    float    rise;       // how far up it goes, in screen pixels; 0 = 36
    float    spread;     // starts up to this many pixels to either side, so that many do not cover each other
    uint16_t font;       // from opx_assets_font; 0 is the engine's
} OPXPopupStyle;

void opx_popup(OpxiumEngine* engine, Vec3 at, const char* text, const OPXPopupStyle* style);

#define OPX_MAX_POPUPS 128

typedef struct {
    char          text[48];
    Vec3          at;
    OPXPopupStyle style;
    float         age, side;
} OPXPopup;

void opx_popups_update(OpxiumEngine* engine, float dt);   // the engine calls these
void opx_popups_draw(OpxiumEngine* engine);

#endif // OPXIUM_POPUP_H
