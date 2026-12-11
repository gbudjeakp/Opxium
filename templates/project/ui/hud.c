#include "ui/hud.h"
#include <clay.h>

// The starter screen. Replace this with your own UI.
void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    (void)engine; (void)input; (void)dt; (void)userData;

    const Clay_Color text  = {205, 214, 244, 255};
    const Clay_Color muted = {147, 153, 178, 255};

    CLAY(CLAY_ID("Root"), {
        .layout = {
            .sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)},
            .padding = CLAY_PADDING_ALL(32),
            .childGap = 10,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
    }) {
        CLAY_TEXT(CLAY_STRING("Your game starts here"),
                  CLAY_TEXT_CONFIG({.fontSize = 32, .textColor = text}));
        CLAY_TEXT(CLAY_STRING("Game logic: scripts/game.c      UI: ui/hud.c"),
                  CLAY_TEXT_CONFIG({.fontSize = 18, .textColor = muted}));
        CLAY_TEXT(CLAY_STRING("Controls: input/controls.json   Window: config/game.json"),
                  CLAY_TEXT_CONFIG({.fontSize = 18, .textColor = muted}));
        CLAY_TEXT(CLAY_STRING("Press Esc to quit"),
                  CLAY_TEXT_CONFIG({.fontSize = 18, .textColor = muted}));
    }
}
