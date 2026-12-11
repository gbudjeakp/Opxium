#include "opxium/opxium.h"
#include "scripts/game.h"
#include "ui/hud.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    // The window title and size come from config/game.json
    OpxiumConfig config = opxium_default_config();
    config.projectRoot = ".";

    OpxiumEngine engine;
    if (opxium_engine_init(&engine, &config) != OPXIUM_SUCCESS) {
        fprintf(stderr, "Could not start the engine\n");
        return EXIT_FAILURE;
    }

    Game game = {0};
    if (!game_init(&game, &engine)) {
        fprintf(stderr, "Could not load the game's files\n");
        opxium_engine_shutdown(&engine);
        return EXIT_FAILURE;
    }

    // Hand the engine our functions; it calls them for us from now on
    opxium_engine_set_update_callback(&engine, game_update, &game);
    opxium_engine_set_fixed_update_callback(&engine, game_fixed_update, &game);
    opxium_engine_set_draw_callback(&engine, game_draw, &game);
    opxium_engine_set_ui_callback(&engine, hud_draw, &game);

    opxium_engine_run(&engine);
    opxium_engine_shutdown(&engine);
    return EXIT_SUCCESS;
}
