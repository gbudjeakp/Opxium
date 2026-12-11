#include "scripts/demo.h"

// ECS system (fixed phase): moves every entity that has a Position and a Follower along the path.
// Running on the fixed timestep keeps the speed independent of frame rate.
static void follow_path_system(OPXWorld* world, OPXEntity entity, float dt, void* userData) {
    DemoState* state = userData;
    DemoPosition* position = opx_component_get(world, entity, state->positionId);
    DemoFollower* follower = opx_component_get(world, entity, state->followerId);
    if (follower->nextTile >= state->pathLength) return;

    Vec2 target = opx_tilemap_tile_center(&state->map, state->path[follower->nextTile]);
    Vec2 toTarget = vec2_sub(target, position->value);
    float dist = vec2_len(toTarget);
    float stepLength = DEMO_WALK_SPEED * state->map.tileSize * dt;

    if (dist <= stepLength) {
        position->value = target;
        follower->nextTile++;
    } else {
        position->value = vec2_add(position->value, vec2_scale(toTarget, stepLength / dist));
    }
}

bool demo_init(DemoState* state, OpxiumEngine* engine) {
    state->volume = 0.7f;
    state->beep   = opx_sound_create_tone(engine->audio, 660.0f, 0.18f);
    opx_audio_set_master_volume(engine->audio, state->volume);

    if (!opx_tilemap_create(&state->map, DEMO_MAP_SIZE, DEMO_MAP_SIZE, 1.0f)) return false;

    state->world = &engine->ecs;
    state->positionId = opx_component_register(state->world, sizeof(DemoPosition));
    state->followerId = opx_component_register(state->world, sizeof(DemoFollower));
    opx_system_add(state->world, OPX_PHASE_FIXED_UPDATE,
                   opx_mask(state->positionId, state->followerId, -1, -1, -1, -1, -1, -1),
                   follow_path_system, state);

    state->walker = opx_entity_create(state->world);
    opx_component_add(state->world, state->walker, state->positionId);
    opx_component_add(state->world, state->walker, state->followerId);

    state->terrain = opx_terrain_default_params();
    state->terrain.seed = 1;
    demo_regenerate(state);
    return true;
}

void demo_shutdown(DemoState* state) {
    opx_tilemap_destroy(&state->map);
}

Vec2 demo_walker_position(const DemoState* state) {
    const DemoPosition* p = opx_component_get(state->world, state->walker, state->positionId);
    return p ? p->value : vec2(0.0f, 0.0f);
}

int demo_walker_next_tile(const DemoState* state) {
    const DemoFollower* f = opx_component_get(state->world, state->walker, state->followerId);
    return f ? f->nextTile : 0;
}

void demo_regenerate(DemoState* state) {
    opx_terrain_generate(&state->map, &state->terrain);
    state->terrain.seed++;
    state->pathLength = 0;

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

    DemoPosition* position = opx_component_get(state->world, state->walker, state->positionId);
    DemoFollower* follower = opx_component_get(state->world, state->walker, state->followerId);
    position->value = opx_tilemap_tile_center(&state->map, best);
    follower->nextTile = 0;
}

void demo_walk_to(DemoState* state, OPXTileCoord goal) {
    OPXTileCoord from = opx_tilemap_world_to_tile(&state->map, demo_walker_position(state));
    int n = opx_path_find(&state->map, from, goal, NULL, state->path, DEMO_PATH_MAX);
    state->pathLength = n > 0 ? n : 0;

    DemoFollower* follower = opx_component_get(state->world, state->walker, state->followerId);
    follower->nextTile = n > 1 ? 1 : 0; // index 0 is the tile we are already on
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
