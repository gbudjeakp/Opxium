#include "opxium/opxium.h"
#include "scripts/features.h"
#include "ui/hud.h"
#include <stdio.h>
#include <stdlib.h>

int main(void) {
    OpxiumConfig config = opxium_default_config();
    config.projectRoot = ".";

    OpxiumEngine engine;
    if (opxium_engine_init(&engine, &config) != OPXIUM_SUCCESS) return EXIT_FAILURE;

    static Features features;
    if (!features_init(&features, &engine)) {
        fprintf(stderr, "Out of memory\n");
        opxium_engine_shutdown(&engine);
        return EXIT_FAILURE;
    }
    opxium_engine_set_update_callback(&engine, features_update, &features);
    opxium_engine_set_fixed_update_callback(&engine, features_fixed_update, &features);
    opxium_engine_set_draw_callback(&engine, features_draw, &features);
    opxium_engine_set_ui_callback(&engine, hud_draw, &features);

    opxium_engine_run(&engine);
    features_shutdown(&features);
    const int code = engine.exitCode;   // not 0 if a check failed (opxium check, or a golden picture)
    opxium_engine_shutdown(&engine);
    return code;
}
