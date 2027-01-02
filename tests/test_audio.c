// Tests for the audio module. Most use the silent engine and look at the sound it would have
// made, so they run anywhere. Opening a real sound device is skipped when there is none.
#include "opxium/audio.h"
#include "opxium/beat.h"
#include "opxium/camera.h"
#include <math.h>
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

#define FRAMES 4800   // a tenth of a second

typedef struct { float left, right; } Heard;

// The average loudness of each speaker over the next tenth of a second
static Heard listen(OPXAudio* audio) {
    static float stereo[FRAMES * 2];
    opx_audio_render(audio, stereo, FRAMES);
    Heard h = {0, 0};
    for (int i = 0; i < FRAMES; i++) {
        h.left  += fabsf(stereo[i * 2]) / FRAMES;
        h.right += fabsf(stereo[i * 2 + 1]) / FRAMES;
    }
    return h;
}

static OPXAudio* silent(void) {
    OPXAudio* audio = NULL;
    CHECK(opx_audio_init_silent(&audio));
    return audio;
}

static bool near(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static void test_playing(void) {
    OPXAudio* audio = silent();
    OPXSoundHandle tone = opx_sound_create_tone(audio, 440.0f, 0.5f);
    CHECK(tone.id != OPX_INVALID_SOUND.id && !opx_sound_is_playing(audio, tone));
    CHECK(listen(audio).left == 0.0f);

    opx_sound_play(audio, tone);
    Heard loud = listen(audio);
    CHECK(loud.left > 0.1f && near(loud.left, loud.right, 1e-4f));   // no position: the same on both sides
    opx_sound_pause(audio, tone);
    listen(audio);
    CHECK(listen(audio).left == 0.0f);
    opx_sound_resume(audio, tone);
    CHECK(listen(audio).left > 0.05f);
    opx_sound_stop(audio, tone);
    CHECK(!opx_sound_is_playing(audio, tone));
    opx_sound_set_volume(audio, tone, 0.5f);
    opx_sound_set_pitch(audio, tone, 1.5f);
    opx_sound_play(audio, tone);
    listen(audio);
    opx_audio_set_master_volume(audio, 0.0f);
    listen(audio);
    CHECK(listen(audio).left == 0.0f);
    for (int i = 0; i < 10; i++) listen(audio);
    CHECK(!opx_sound_is_playing(audio, tone));                       // it ended by itself
    opx_audio_destroy(audio);
}

static void test_files_and_handles(void) {
    OPXAudio* audio = silent();
    // Files: a missing file gives an invalid handle, never a crash
    OPXSoundHandle missing = opx_sound_load(audio, "audio/does-not-exist.ogg", false);
    CHECK(missing.id == OPX_INVALID_SOUND.id);

    // The tutorial game's OGG effects must decode (this is what stb_vorbis is for)
    OPXSoundHandle coin = opx_sound_load(audio, "examples/coin-quest/audio/sfx/coin.ogg", false);
    CHECK(coin.id != OPX_INVALID_SOUND.id);
    OPXSoundHandle streamed = opx_sound_load(audio, "examples/coin-quest/audio/sfx/win.ogg", true);
    CHECK(streamed.id != OPX_INVALID_SOUND.id);

    OPXSoundHandle second = opx_sound_copy(audio, coin);
    CHECK(second.id != OPX_INVALID_SOUND.id && second.id != coin.id);
    CHECK(opx_sound_copy(audio, streamed).id == OPX_INVALID_SOUND.id);
    opx_sound_play_once(audio, streamed);                            // works, without overlapping itself
    CHECK(opx_sound_is_playing(audio, streamed));
    opx_sound_play_once(audio, coin);
    CHECK(listen(audio).left > 0.0f);
    opx_sound_unload(audio, coin);                                   // also ends the copy that is playing
    opx_sound_unload(audio, streamed);
    listen(audio);
    CHECK(listen(audio).left == 0.0f);
    opx_sound_play(audio, second);                                   // a copy does not need the original
    CHECK(listen(audio).left > 0.0f);

    // Invalid and already-unloaded handles, and no audio at all, are safe to use
    opx_sound_play(audio, OPX_INVALID_SOUND);
    opx_sound_play_at(audio, coin, vec3_zero());
    opx_sound_set_volume(audio, OPX_INVALID_SOUND, 1.0f);
    opx_sound_stop(audio, coin);
    CHECK(!opx_sound_is_playing(audio, OPX_INVALID_SOUND) && !opx_sound_is_playing(audio, coin));
    opx_sound_play(NULL, second);
    opx_sound_play_at(NULL, second, vec3_zero());
    opx_sound_set_position(NULL, second, vec3_zero());
    opx_audio_set_listener(NULL, (OPXListener){0});
    CHECK(opx_audio_loudness(NULL, vec3_zero()) == 0.0f);

    // There is no fixed number of sounds, and an unloaded slot is used again
    OPXSoundHandle last = OPX_INVALID_SOUND;
    for (int i = 0; i < 1000; i++) {
        last = opx_sound_create_tone(audio, 220.0f + (float)i, 0.01f);
        CHECK(last.id != OPX_INVALID_SOUND.id);
    }
    opx_sound_unload(audio, last);
    CHECK(opx_sound_create_tone(audio, 220.0f, 0.01f).id == last.id);
    opx_audio_destroy(audio);
}

// What each speaker plays for a sound at this place, as a part of the same sound without one
static Heard heard_at(OPXAudio* audio, Vec3 position) {
    OPXSoundHandle plain = opx_sound_create_tone(audio, 440.0f, 2.0f), tone = opx_sound_copy(audio, plain);
    opx_sound_play(audio, plain);
    listen(audio);
    Heard full = listen(audio);
    opx_sound_unload(audio, plain);
    opx_sound_set_position(audio, tone, position);
    opx_sound_play(audio, tone);
    listen(audio);                                                   // changes are smoothed: let it settle
    Heard h = listen(audio);
    opx_sound_unload(audio, tone);
    return (Heard){h.left / full.left, h.right / full.right};
}

static void test_places(void) {
    OPXAudio* audio = silent();
    OPXCamera cam = opx_camera_default();
    cam.position = vec2(1000, 500);
    cam.viewW = 1600;
    cam.viewH = 900;
    cam.zoom = 2;                                                    // so 800 world units wide
    OPXListener l = opx_listener_from_camera(&cam);
    CHECK(l.position.x == 1000 && l.position.y == 500 && l.fullRange == 200 && l.silentRange == 800);
    opx_audio_set_listener(audio, l);

    Heard middle = heard_at(audio, vec3(1000, 500, 0));
    CHECK(near(middle.left, middle.right, 0.01f) && middle.left > 0.65f);
    Heard right = heard_at(audio, vec3(1150, 500, 0)), left = heard_at(audio, vec3(850, 500, 0));
    CHECK(right.right > right.left * 1.5f && left.left > left.right * 1.5f);
    CHECK(near(right.right, left.left, 0.01f) && near(right.left, left.right, 0.01f));
    Heard below = heard_at(audio, vec3(1000, 650, 0));               // lower on the screen: not to one side
    CHECK(near(below.left, below.right, 0.01f));

    // Quieter with distance, until there is nothing
    Heard further = heard_at(audio, vec3(1500, 500, 0)), gone = heard_at(audio, vec3(1900, 500, 0));
    CHECK(further.right > 0.0f && further.right < right.right * 0.7f);
    CHECK(gone.left == 0.0f && gone.right == 0.0f);
    CHECK(opx_audio_loudness(audio, vec3(1100, 500, 0)) == 1.0f && opx_audio_loudness(audio, vec3(1900, 500, 0)) == 0.0f);
    float part = opx_audio_loudness(audio, vec3(1500, 500, 0));
    CHECK(part > 0.3f && part < 0.7f);

    // When the camera goes there, it is heard again
    l.position = vec3(1900, 500, 0);
    opx_audio_set_listener(audio, l);
    CHECK(heard_at(audio, vec3(1900, 500, 0)).left > 0.65f);

    // On a diamond grid, further along X and back along Y is to the right
    cam.projection = OPX_PROJ_ISO;
    opx_audio_set_listener(audio, opx_listener_from_camera(&cam));
    right = heard_at(audio, vec3(1100, 400, 0));
    CHECK(right.right > right.left * 1.5f);
    Heard front = heard_at(audio, vec3(1100, 600, 0));
    CHECK(near(front.left, front.right, 0.01f));

    // A sound with a range of its own, and one that gives its place up
    OPXSoundHandle cricket = opx_sound_create_tone(audio, 440.0f, 5.0f);
    opx_sound_set_range(audio, cricket, 10, 50);
    opx_sound_set_position(audio, cricket, vec3(1000, 500, 0));
    opx_sound_play(audio, cricket);
    listen(audio);
    CHECK(listen(audio).left > 0.1f);
    opx_sound_set_position(audio, cricket, vec3(1060, 500, 0));
    listen(audio);
    CHECK(listen(audio).right == 0.0f);
    opx_sound_clear_position(audio, cricket);
    listen(audio);
    Heard all = listen(audio);
    CHECK(all.left > 0.1f && near(all.left, all.right, 1e-4f));
    opx_audio_destroy(audio);
}

static void test_voices(void) {
    OPXAudio* audio = silent();
    opx_audio_set_listener(audio, (OPXListener){vec3_zero(), vec3(1, 0, 0), 100, 400});
    OPXSoundHandle tone = opx_sound_create_tone(audio, 440.0f, 1.0f);
    opx_sound_set_volume(audio, tone, 0.1f);

    // It overlaps itself: ten at once are ten times as loud
    opx_sound_play_once(audio, tone);
    float one = listen(audio).left;
    for (int i = 0; i < 12; i++) listen(audio);
    CHECK(listen(audio).left == 0.0f);
    for (int i = 0; i < 10; i++) opx_sound_play_once(audio, tone);
    CHECK(near(listen(audio).left, one * 10, one * 0.5f));
    CHECK(!opx_sound_is_playing(audio, tone));                       // the sound itself was not used
    for (int i = 0; i < 12; i++) listen(audio);

    // Thousands far away change nothing, and one close by is heard however busy it is
    for (int i = 0; i < 5000; i++) opx_sound_play_at(audio, tone, vec3(5000 + (float)i, 0, 0));
    CHECK(listen(audio).left == 0.0f);
    for (int i = 0; i < 500; i++) opx_sound_play_at(audio, tone, vec3(0, 390, 0));
    OPXSoundHandle shout = opx_sound_create_tone(audio, 880.0f, 1.0f);
    float before = listen(audio).left;
    opx_sound_play_at(audio, shout, vec3_zero());
    CHECK(listen(audio).left > before + 0.1f);
    opx_audio_destroy(audio);
}

static void test_real_device(void) {
    OPXAudio* audio = NULL;
    if (!opx_audio_init(&audio)) {
        printf("no audio device available: skipped opening one\n");
        return;
    }
    opx_audio_set_master_volume(audio, 0.0f);
    OPXSoundHandle tone = opx_sound_create_tone(audio, 440.0f, 0.1f);
    opx_sound_play(audio, tone);
    for (int i = 0; i < 100; i++) opx_sound_play_at(audio, tone, vec3((float)i, 0, 0));
    opx_audio_destroy(audio);
}

static void test_groups(void) {
    OPXAudio* audio = silent();
    OPXSoundHandle high = opx_sound_create_tone(audio, 6000.0f, 3.0f), low = opx_sound_create_tone(audio, 100.0f, 3.0f);
    opx_sound_play(audio, high);
    const float open = listen(audio).left;
    opx_audio_set_filter(audio, OPX_AUDIO_EFFECTS, 400);
    for (int i = 0; i < 4; i++) listen(audio);
    CHECK(listen(audio).left < open * 0.1f);                     // the high one is gone
    opx_sound_stop(audio, high);
    opx_sound_play(audio, low);
    listen(audio);
    CHECK(listen(audio).left > open * 0.6f);                     // the low one is not
    opx_sound_stop(audio, low);
    opx_audio_set_filter(audio, OPX_AUDIO_EFFECTS, 0);
    for (int i = 0; i < 4; i++) listen(audio);

    OPXSoundHandle blip = opx_sound_create_tone(audio, 440.0f, 0.05f);
    opx_audio_set_echo(audio, OPX_AUDIO_EFFECTS, 0.5f, 0.3f, 0.5f);
    for (int i = 0; i < 2; i++) listen(audio);
    opx_sound_play(audio, blip);
    const float first = listen(audio).left, rest = listen(audio).left;
    listen(audio);
    const float back = listen(audio).left;
    CHECK(first > 0.02f && rest < first * 0.01f && near(back, first * 0.5f, first * 0.1f));
    listen(audio); listen(audio);
    CHECK(near(listen(audio).left, first * 0.25f, first * 0.1f));
    opx_audio_set_echo(audio, OPX_AUDIO_EFFECTS, 0, 0.3f, 0);
    for (int i = 0; i < 12; i++) listen(audio);
    CHECK(listen(audio).left < 1e-4f);

    // Music goes down while someone talks
    OPXSoundHandle voice = opx_sound_create_tone(audio, 440.0f, 0.5f);
    opx_sound_set_group(audio, low, OPX_AUDIO_MUSIC);
    opx_sound_set_group(audio, voice, OPX_AUDIO_VOICE);
    opx_audio_set_group_volume(audio, OPX_AUDIO_VOICE, 0);
    opx_audio_duck(audio, OPX_AUDIO_VOICE, OPX_AUDIO_MUSIC, 0.25f);
    opx_sound_set_looping(audio, low, true);
    opx_sound_play(audio, low);
    opx_audio_update(audio, 0.1f);
    const float full = listen(audio).left;
    opx_sound_play(audio, voice);
    for (int i = 0; i < 10; i++) opx_audio_update(audio, 0.1f);
    listen(audio);
    CHECK(near(listen(audio).left, full * 0.25f, full * 0.06f));
    for (int i = 0; i < 6; i++) listen(audio);
    for (int i = 0; i < 10; i++) opx_audio_update(audio, 0.1f);
    listen(audio);
    CHECK(listen(audio).left > full * 0.6f);
    opx_audio_destroy(audio);
}

static void test_limit(void) {
    OPXAudio* audio = silent();
    OPXSoundHandle tone = opx_sound_create_tone(audio, 440.0f, 2.0f);
    opx_sound_play_once(audio, tone);
    const float one = listen(audio).left;
    for (int i = 0; i < 5; i++) opx_sound_play_once(audio, tone);
    CHECK(listen(audio).left > one * 3);
    for (int i = 0; i < 25; i++) listen(audio);
    opx_sound_set_limit(audio, tone, 1);
    for (int i = 0; i < 6; i++) opx_sound_play_once(audio, tone);
    CHECK(near(listen(audio).left, one, one * 0.1f));
    opx_sound_set_variation(audio, tone, 0, 0.5f);
    float least = 1e9f, most = 0;
    for (int i = 0; i < 20; i++) { opx_sound_play_once(audio, tone); const float l = listen(audio).left; least = fminf(least, l); most = fmaxf(most, l); }
    CHECK(least > one * 0.4f && most < one * 1.6f && most > least * 1.3f);
    opx_audio_destroy(audio);
}

static void test_beat(void) {
    OPXAudio* audio = silent();
    OPXSoundHandle parts[2] = {opx_sound_create_tone(audio, 200, 4), opx_sound_create_tone(audio, 300, 4)};
    OPXSoundHandle other = opx_sound_create_tone(audio, 250, 4);
    OPXBeat a, b;
    opx_beat_make(&a, audio, parts, 2, 120, 4);
    opx_beat_make(&b, audio, &other, 1, 120, 4);
    opx_beat_start(&a, 0);
    int beats = 0, bars = 0, changedAt = -1;
    opx_beat_intensity(&a, 1);
    for (int i = 0; i < 65; i++) {                                // 6.5 seconds, past the loop at 4
        listen(audio);
        opx_beat_update(&a, 0.1f);
        opx_audio_update(audio, 0.1f);
        beats += a.beat;
        bars  += a.bar;
        if (changedAt < 0 && opx_sound_volume(audio, parts[1]) > 0) changedAt = beats;
    }
    CHECK(beats == 12 || beats == 13);
    CHECK(bars == 3 && changedAt == 4);                           // the second part waited for the bar
    CHECK(near(opx_sound_seconds(audio, parts[0]), opx_sound_seconds(audio, parts[1]), 1e-5f));
    opx_beat_switch(&a, &b);
    bool early = false;
    for (int i = 0; i < 30 && a.playing; i++) {
        listen(audio);
        early = early || opx_sound_is_playing(audio, other);
        opx_beat_update(&a, 0.1f);
        opx_audio_update(audio, 0.1f);
    }
    CHECK(!a.playing && b.playing && !early);
    listen(audio); listen(audio);
    CHECK(opx_sound_is_playing(audio, other));
    opx_audio_destroy(audio);
}

int main(void) {
    test_playing();
    test_groups();
    test_limit();
    test_beat();
    test_files_and_handles();
    test_places();
    test_voices();
    test_real_device();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
