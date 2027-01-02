/*
 * Opxium demo project.
 * Follows the standard project layout: see docs/project-structure.md
 */

#include "opxium/opxium.h"
#include "scripts/demo.h"
#include "ui/hud.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    printf("Opxium Engine v%d.%d.%d\n", OPXIUM_VERSION_MAJOR, OPXIUM_VERSION_MINOR, OPXIUM_VERSION_PATCH);

    // Window title and size come from config/game.json
    OpxiumConfig config = opxium_default_config();
    config.projectRoot = ".";

    OpxiumEngine engine;
    OpxiumResult result = opxium_engine_init(&engine, &config);
    if (result != OPXIUM_SUCCESS) {
        fprintf(stderr, "Failed to initialize engine (error: %d)\n", result);
        return EXIT_FAILURE;
    }

    DemoState demo = {0};
    if (!demo_init(&demo, &engine)) {
        fprintf(stderr, "Failed to create the demo world\n");
        opxium_engine_shutdown(&engine);
        return EXIT_FAILURE;
    }
    opxium_engine_set_update_callback(&engine, demo_update, &demo);
    opxium_engine_set_ui_callback(&engine, hud_draw, &demo);

    opxium_engine_run(&engine);
    demo_shutdown(&demo);
    const int code = engine.exitCode;   // not 0 if a check failed (opxium check, or a golden picture)
    opxium_engine_shutdown(&engine);
    return code;
}
