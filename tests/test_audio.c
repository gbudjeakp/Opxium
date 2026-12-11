// Tests for the audio module. Needs a sound device; when there is none (a server, CI) the tests
// are skipped and the program still exits 0.
#include "opxium/audio.h"
#include <stdio.h>
#include <stdlib.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

int main(void) {
    OPXAudio* audio = NULL;
    if (!opx_audio_init(&audio)) {
        printf("SKIP: no audio device available\n");
        return 0;
    }

    // Generated tones
    OPXSoundHandle tone = opx_sound_create_tone(audio, 440.0f, 0.1f);
    CHECK(tone.id != OPX_INVALID_SOUND.id);
    opx_sound_set_volume(audio, tone, 0.5f);
    opx_sound_set_pitch(audio, tone, 1.5f);
    opx_sound_set_looping(audio, tone, false);
    opx_sound_play(audio, tone);
    opx_sound_pause(audio, tone);
    opx_sound_resume(audio, tone);
    opx_sound_stop(audio, tone);
    CHECK(!opx_sound_is_playing(audio, tone));
    opx_audio_set_master_volume(audio, 0.0f);          // keep the test silent from here on

    // Files: a missing file gives an invalid handle, never a crash
    OPXSoundHandle missing = opx_sound_load(audio, "audio/does-not-exist.ogg", false);
    CHECK(missing.id == OPX_INVALID_SOUND.id);

    // The tutorial game's OGG effects must decode (this is what stb_vorbis is for)
    OPXSoundHandle coin = opx_sound_load(audio, "examples/coin-quest/audio/sfx/coin.ogg", false);
    CHECK(coin.id != OPX_INVALID_SOUND.id);
    OPXSoundHandle streamed = opx_sound_load(audio, "examples/coin-quest/audio/sfx/win.ogg", true);
    CHECK(streamed.id != OPX_INVALID_SOUND.id);
    opx_sound_play(audio, coin);
    opx_sound_unload(audio, coin);
    opx_sound_unload(audio, streamed);

    // Invalid and already-unloaded handles are safe to use
    opx_sound_play(audio, OPX_INVALID_SOUND);
    opx_sound_set_volume(audio, OPX_INVALID_SOUND, 1.0f);
    opx_sound_stop(audio, coin);
    CHECK(!opx_sound_is_playing(audio, OPX_INVALID_SOUND));
    CHECK(!opx_sound_is_playing(audio, coin));

    // Slots are limited
    int created = 0;
    for (int i = 0; i < OPX_MAX_SOUNDS + 8; i++)
        if (opx_sound_create_tone(audio, 220.0f + (float)i, 0.01f).id != OPX_INVALID_SOUND.id) created++;
    CHECK(created <= OPX_MAX_SOUNDS);

    opx_audio_destroy(audio);
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
