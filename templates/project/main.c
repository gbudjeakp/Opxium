#include "opxium/opxium.h"
#include "scripts/game.h"
#include "ui/hud.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    // Window title and size come from config/game.json
    OpxiumConfig config = opxium_default_config();
    config.projectRoot = ".";

    OpxiumEngine engine;
    OpxiumResult result = opxium_engine_init(&engine, &config);
    if (result != OPXIUM_SUCCESS) {
        fprintf(stderr, "Failed to initialize engine (error: %d)\n", result);
        return EXIT_FAILURE;
    }

    opxium_engine_set_update_callback(&engine, game_update, NULL);
    opxium_engine_set_ui_callback(&engine, hud_draw, NULL);

    opxium_engine_run(&engine);
    opxium_engine_shutdown(&engine);
    return EXIT_SUCCESS;
}
