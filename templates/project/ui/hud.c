#include "ui/hud.h"
#include <clay.h>

void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    (void)engine; (void)input; (void)dt; (void)userData;

    CLAY(CLAY_ID("Root"), {
        .layout = {
            .sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)},
            .padding = CLAY_PADDING_ALL(24),
        },
    }) {
        CLAY_TEXT(CLAY_STRING("Hello from Opxium"),
                  CLAY_TEXT_CONFIG({.fontSize = 28, .textColor = {205, 214, 244, 255}}));
    }
}
