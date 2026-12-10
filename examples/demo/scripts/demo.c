#include "scripts/demo.h"

bool demo_init(DemoState* state, OpxiumEngine* engine) {
    state->volume = 0.7f;
    state->beep   = opx_sound_create_tone(engine->audio, 660.0f, 0.18f);
    opx_audio_set_master_volume(engine->audio, state->volume);

    if (!opx_tilemap_create(&state->map, DEMO_MAP_SIZE, DEMO_MAP_SIZE, 1.0f)) return false;
    state->terrain = opx_terrain_default_params();
    state->terrain.seed = 1;
    demo_regenerate(state);
    return true;
}

void demo_shutdown(DemoState* state) {
    opx_tilemap_destroy(&state->map);
}

void demo_regenerate(DemoState* state) {
    opx_terrain_generate(&state->map, &state->terrain);
    state->terrain.seed++;
    state->pathLength = 0;
    state->pathIndex = 0;

    // Start on the land tile closest to the centre
    OPXTileCoord best = {DEMO_MAP_SIZE / 2, DEMO_MAP_SIZE / 2};
    int bestDist = -1;
    for (int y = 0; y < state->map.height; y++) {
        for (int x = 0; x < state->map.width; x++) {
            if (opx_tilemap_is_blocked(&state->map, x, y)) continue;
            int dx = x - DEMO_MAP_SIZE / 2, dy = y - DEMO_MAP_SIZE / 2;
            int dist = dx * dx + dy * dy;
            if (bestDist < 0 || dist < bestDist) { bestDist = dist; best = (OPXTileCoord){x, y}; }
        }
    }
    state->walker = opx_tilemap_tile_center(&state->map, best);
}

void demo_walk_to(DemoState* state, OPXTileCoord goal) {
    OPXTileCoord from = opx_tilemap_world_to_tile(&state->map, state->walker);
    int n = opx_path_find(&state->map, from, goal, NULL, state->path, DEMO_PATH_MAX);
    state->pathLength = n > 0 ? n : 0;
    state->pathIndex = n > 1 ? 1 : 0; // index 0 is the tile we are already on
}

void demo_update(OpxiumEngine* engine, float dt, void* userData) {
    DemoState* state = userData;
    (void)dt;

    if (opx_action_pressed(&engine->input, "play_sound"))
        opx_sound_play(engine->audio, state->beep);
    if (opx_action_pressed(&engine->input, "regenerate"))
        demo_regenerate(state);
    if (opx_action_pressed(&engine->input, "quit"))
        opxium_engine_request_quit(engine);
}

// Runs at a constant step, so the walker's speed does not depend on frame rate
void demo_fixed_update(OpxiumEngine* engine, float dt, void* userData) {
    DemoState* state = userData;
    (void)engine;
    if (state->pathIndex >= state->pathLength) return;

    Vec2 target = opx_tilemap_tile_center(&state->map, state->path[state->pathIndex]);
    Vec2 toTarget = vec2_sub(target, state->walker);
    float dist = vec2_len(toTarget);
    float stepLength = DEMO_WALK_SPEED * state->map.tileSize * dt;

    if (dist <= stepLength) {
        state->walker = target;
        state->pathIndex++;
    } else {
        state->walker = vec2_add(state->walker, vec2_scale(toTarget, stepLength / dist));
    }
}
