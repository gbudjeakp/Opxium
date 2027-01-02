// Unit tests for events, state machines, the spatial grid, translations, sound groups and fades
#include "opxium/audio.h"
#include "opxium/events.h"
#include "opxium/random.h"
#include "opxium/shortcuts.h"
#include "opxium/spatial.h"
#include "opxium/translate.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

// ── Events ──

static int total, everything, removedBy;
static OPXEvents* shared;
static int selfId;

static void add(const char* name, const void* data, void* user) {
    (void)name;
    total += *(const int*)data * (user ? *(int*)user : 1);
}
static void count_all(const char* name, const void* data, void* user) { (void)name; (void)data; (void)user; everything++; }
static void remove_self(const char* name, const void* data, void* user) {
    (void)name; (void)data; (void)user;
    removedBy++;
    opx_off(shared, selfId);                       // safe while events are being sent
    opx_on(shared, "coin", count_all, NULL);       // heard from the next event on
}

static void test_events(void) {
    OPXEvents ev = {0};
    shared = &ev;
    int twice = 2;
    int a = opx_on(&ev, "coin", add, NULL);
    opx_on(&ev, "coin", add, &twice);
    opx_on(&ev, "*", count_all, NULL);
    int value = 5;
    CHECK(opx_emit(&ev, "coin", &value) == 3);
    CHECK(total == 15 && everything == 1);
    CHECK(opx_emit(&ev, "door", &value) == 1 && everything == 2 && total == 15);
    opx_off(&ev, a);
    opx_emit(&ev, "coin", &value);
    CHECK(total == 25);

    selfId = opx_on(&ev, "coin", remove_self, NULL);
    opx_emit(&ev, "coin", &value);
    CHECK(removedBy == 1 && everything == 4);      // the new listener did not hear this one
    opx_emit(&ev, "coin", &value);
    CHECK(removedBy == 1 && everything == 6);      // now it did, and the other is gone
    opx_events_free(&ev);
    CHECK(ev.count == 0 && opx_emit(&ev, "coin", &value) == 0);
}

// ── State machines ──

static void test_states(void) {
    enum { IDLE, CHASE };
    OPXStateMachine sm = opx_states(IDLE);
    CHECK(opx_state_entered(&sm) && opx_state_is(&sm, IDLE));
    opx_state_update(&sm, 0.5f);
    CHECK(!opx_state_entered(&sm) && opx_state_time(&sm) == 0.0f);   // the first update only clears it
    opx_state_update(&sm, 0.5f);
    CHECK(fabsf(opx_state_time(&sm) - 0.5f) < 1e-6f);
    opx_state_go(&sm, CHASE);
    CHECK(opx_state_entered(&sm) && sm.previous == IDLE && opx_state_time(&sm) == 0.0f);
    opx_state_update(&sm, 0.1f);
    opx_state_go(&sm, CHASE);                                       // already there: nothing
    CHECK(!opx_state_entered(&sm));
    opx_state_restart(&sm);
    CHECK(opx_state_entered(&sm) && sm.previous == CHASE);
}

// ── Grid ──

static bool has(const int* ids, int n, int id) {
    for (int i = 0; i < n; i++) if (ids[i] == id) return true;
    return false;
}

static void test_grid(void) {
    OPXGrid g;
    opx_grid_init(&g, 32);
    opx_grid_add(&g, 1, (OPXRect){0, 0, 10, 10});
    opx_grid_add(&g, 2, (OPXRect){20, 20, 100, 100});      // spans many cells
    opx_grid_add_point(&g, 3, vec2(500, 500));
    opx_grid_add(&g, 4, (OPXRect){-50, -50, 5, 5});        // below zero works too
    CHECK(opx_grid_count(&g) == 4);
    int out[8];
    int n = opx_grid_query(&g, (OPXRect){0, 0, 64, 64}, out, 8);
    CHECK(n == 2 && has(out, n, 1) && has(out, n, 2));      // 2 once, though it is in many cells
    n = opx_grid_query(&g, (OPXRect){-60, -60, 20, 20}, out, 8);
    CHECK(n == 1 && out[0] == 4);
    n = opx_grid_query_circle(&g, vec2(505, 500), 6, out, 8);
    CHECK(n == 1 && out[0] == 3);
    CHECK(opx_grid_query_circle(&g, vec2(505, 500), 4, out, 8) == 0);
    CHECK(opx_grid_nearest(&g, vec2(0, 0), 1000, -1) == 1);
    CHECK(opx_grid_nearest(&g, vec2(5, 5), 1000, 1) == 4);   // leaving itself out: 4 is nearer than 2
    CHECK(opx_grid_query(&g, (OPXRect){0, 0, 64, 64}, NULL, 0) == 2);   // only counting

    // Many things: the answers match testing every one
    opx_grid_clear(&g);
    CHECK(opx_grid_count(&g) == 0);
    OPXRandom rng = opx_random_make(9);
    OPXRect boxes[2000];
    for (int i = 0; i < 2000; i++) {
        boxes[i] = (OPXRect){opx_random_float(&rng, -1000, 1000), opx_random_float(&rng, -1000, 1000), 8, 8};
        opx_grid_add(&g, i, boxes[i]);
    }
    int* found = malloc(sizeof(int) * 2000);
    OPXRect area = {-100, -100, 250, 180};
    n = opx_grid_query(&g, area, found, 2000);
    int expected = 0;
    for (int i = 0; i < 2000; i++) {
        OPXRect b = boxes[i];
        if (b.x <= area.x + area.w && area.x <= b.x + b.w && b.y <= area.y + area.h && area.y <= b.y + b.h) {
            expected++;
            CHECK(has(found, n, i));
        }
    }
    CHECK(n == expected && n > 0);
    free(found);
    opx_grid_free(&g);
}

// ── Translations ──

static void test_translate(void) {
    opx_language_clear();
    CHECK(strcmp(opx_tr("menu.play"), "menu.play") == 0);             // the key, never blank
    CHECK(opx_language_text("{\"menu\": {\"play\": \"Play\", \"quit\": \"Quit\"}, \"coins\": \"{0} of {1} coins\"}"));
    CHECK(opx_language_text("{\"menu\": {\"play\": \"Jouer\"}, \"coins\": \"{0} pièces sur {1}\"}"));   // over it
    CHECK(strcmp(opx_tr("menu.play"), "Jouer") == 0);
    CHECK(strcmp(opx_tr("menu.quit"), "Quit") == 0);                   // falls back to the first
    CHECK(strcmp(opx_trf("coins", "3", "10"), "3 pièces sur 10") == 0);
    CHECK(strcmp(opx_trf("coins", "3"), "3 pièces sur ") == 0);         // a word missing: left empty
    const char* one = opx_trf("coins", "1", "2");
    const char* two = opx_trf("coins", "5", "6");
    CHECK(strcmp(one, "1 pièces sur 2") == 0 && strcmp(two, "5 pièces sur 6") == 0);   // both still good
    CHECK(opx_tr_has("menu.quit") && !opx_tr_has("menu.nothing"));
    CHECK(!opx_language_text("[1, 2]"));
    opx_language_clear();
    CHECK(!opx_tr_has("menu.play"));
}

// ── Sound groups ──

static float loudest(OPXAudio* audio, int frames) {
    float* pcm = malloc(sizeof(float) * 2 * (size_t)frames);
    opx_audio_render(audio, pcm, (uint32_t)frames);
    float peak = 0;
    for (int i = 0; i < frames * 2; i++) peak = fmaxf(peak, fabsf(pcm[i]));
    free(pcm);
    return peak;
}

static void test_sound_groups(void) {
    OPXAudio* audio = NULL;
    CHECK(opx_audio_init_silent(&audio));
    if (!audio) return;
    OPXSoundHandle beep = opx_sound_create_tone(audio, 440, 1.0f);
    opx_sound_play_once(audio, beep);
    float full = loudest(audio, 2048);
    CHECK(full > 0.1f);

    opx_audio_set_group_volume(audio, OPX_AUDIO_EFFECTS, 0.0f);
    CHECK(opx_audio_group_volume(audio, OPX_AUDIO_EFFECTS) == 0.0f);
    opx_sound_play_once(audio, beep);
    CHECK(loudest(audio, 2048) < 0.001f);                          // effects are silent

    opx_sound_set_group(audio, beep, OPX_AUDIO_MUSIC);             // its copies follow
    opx_sound_play_once(audio, beep);
    CHECK(loudest(audio, 2048) > 0.1f);
    // The same sounds before and after: how loud several are together depends on how their waves meet
    const float before = loudest(audio, 2048);
    opx_audio_set_group_volume(audio, OPX_AUDIO_MUSIC, 0.5f);
    const float half = loudest(audio, 2048);
    CHECK(half > before * 0.35f && half < before * 0.55f);

    // Fading: from silence up, and stopping after a fade out
    opx_audio_set_group_volume(audio, OPX_AUDIO_MUSIC, 1.0f);
    opx_audio_set_group_volume(audio, OPX_AUDIO_EFFECTS, 1.0f);
    loudest(audio, 60000);                                          // the beeps have ended
    CHECK(loudest(audio, 480) < 0.001f);
    OPXSoundHandle hum = opx_sound_create_tone(audio, 220, 4.0f);
    opx_sound_set_looping(audio, hum, true);
    opx_sound_set_volume(audio, hum, 0.8f);
    opx_sound_play_faded(audio, hum, 0.5f);
    float start = loudest(audio, 480);                              // the first hundredth of a second
    CHECK(start < 0.01f);
    for (int i = 0; i < 15; i++) { opx_audio_update(audio, 1.0f / 60); loudest(audio, 800); }
    CHECK(fabsf(opx_sound_volume(audio, hum) - 0.4f) < 0.02f);      // half way up
    for (int i = 0; i < 30; i++) { opx_audio_update(audio, 1.0f / 60); loudest(audio, 800); }
    float later = loudest(audio, 480);
    CHECK(later > 0.1f && fabsf(opx_sound_volume(audio, hum) - 0.8f) < 1e-4f);
    opx_sound_stop_faded(audio, hum, 0.1f);
    CHECK(opx_sound_is_playing(audio, hum));                        // still fading
    for (int i = 0; i < 10; i++) opx_audio_update(audio, 1.0f / 60);
    CHECK(!opx_sound_is_playing(audio, hum));
    CHECK(fabsf(opx_sound_volume(audio, hum) - 0.8f) < 1e-4f);      // as loud as before, for next time
    opx_audio_destroy(audio);
}

// ── Time and fades (no window: only the engine's numbers) ──

static void test_time_and_fades(void) {
    OpxiumEngine* engine = calloc(1, sizeof(OpxiumEngine));
    engine->timeScale = 1.0f;
    opx_pause(engine, true);
    CHECK(opx_is_paused(engine));
    opx_pause(engine, false);
    opx_time_scale(engine, -2);
    CHECK(engine->timeScale == 0.0f);
    opx_hit_stop(engine, 0.1f);
    opx_hit_stop(engine, 0.05f);                                    // the longer one is kept
    CHECK(fabsf(engine->hitStop - 0.1f) < 1e-6f);

    opx_fade_out(engine, 0.5f, 0x102030);
    CHECK(opx_fading(engine) && opx_fade_amount(engine) == 0.0f);
    for (int i = 0; i < 15; i++) opx_fade_update(engine, 1.0f / 60);
    CHECK(fabsf(opx_fade_amount(engine) - 0.5f) < 0.01f);
    for (int i = 0; i < 30; i++) opx_fade_update(engine, 1.0f / 60);
    CHECK(opx_fade_amount(engine) == 1.0f && !opx_fading(engine) && engine->fadeColor == 0x102030);
    opx_fade_in(engine, 0);                                         // at once
    CHECK(opx_fade_amount(engine) == 0.0f);
    free(engine);
}

int main(void) {
    test_events();
    test_states();
    test_grid();
    test_translate();
    test_sound_groups();
    test_time_and_fades();
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    printf("All tests passed\n");
    return 0;
}
