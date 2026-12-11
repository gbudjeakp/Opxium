#include "ui/hud.h"
#include "scripts/game.h"
#include <clay.h>
#include <stdio.h>
#include <string.h>

static Clay_String as_clay_string(const char* text) {
    return (Clay_String){.isStaticallyAllocated = false, .length = (int32_t)strlen(text), .chars = text};
}

void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    (void)input; (void)dt;
    Game* game = userData;
    if (!engine->sceneLoaded) return;

    // Clay reads these strings after this function returns, so they must outlive it
    static char score[48], hint[96];
    bool island = engine->scene.mode == OPX_SCENE_TOPDOWN_25D;
    snprintf(score, sizeof(score), "Coins left: %d    Score: %d", game_coins_left(game, engine), game->score);
    snprintf(hint, sizeof(hint), island ? "2.5D island: WASD or arrows to walk, Space to jump. Find the flag."
                                        : "2D tower: A/D or arrows to run, Space to jump, S to drop through. Find the flag.");

    const Clay_Color panel = {18, 24, 38, 215};
    const Clay_Color text  = {240, 244, 250, 255};
    const Clay_Color muted = {170, 186, 210, 255};

    CLAY(CLAY_ID("HudRoot"), {
        .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)}, .padding = CLAY_PADDING_ALL(16)},
    }) {
        CLAY(CLAY_ID("HudPanel"), {
            .layout = {
                .sizing = {CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0)},
                .padding = CLAY_PADDING_ALL(12),
                .childGap = 6,
                .layoutDirection = CLAY_TOP_TO_BOTTOM,
            },
            .backgroundColor = panel,
        }) {
            CLAY_TEXT(as_clay_string(score), CLAY_TEXT_CONFIG({.fontSize = 24, .textColor = text}));
            CLAY_TEXT(as_clay_string(hint), CLAY_TEXT_CONFIG({.fontSize = 16, .textColor = muted}));
        }
    }
}
