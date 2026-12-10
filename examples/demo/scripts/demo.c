#include "scripts/demo.h"

void demo_init(DemoState* state, OpxiumEngine* engine) {
    state->volume = 0.7f;
    state->beep   = opx_sound_create_tone(engine->audio, 660.0f, 0.18f);
    opx_audio_set_master_volume(engine->audio, state->volume);
}

void demo_update(OpxiumEngine* engine, float dt, void* userData) {
    DemoState* state = userData;
    (void)dt;

    if (opx_action_pressed(&engine->input, "play_sound"))
        opx_sound_play(engine->audio, state->beep);
    if (opx_action_pressed(&engine->input, "quit"))
        opxium_engine_request_quit(engine);
}
