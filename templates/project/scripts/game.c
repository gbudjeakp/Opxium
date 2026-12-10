#include "scripts/game.h"

void game_update(OpxiumEngine* engine, float dt, void* userData) {
    (void)dt;
    (void)userData;

    // Actions are defined in input/controls.json
    if (opx_action_pressed(&engine->input, "quit"))
        opxium_engine_request_quit(engine);
}
