#include "opxium/beat.h"
#include <math.h>
#include <string.h>

void opx_beat_make(OPXBeat* b, OPXAudio* audio, const OPXSoundHandle* layers, int count, float bpm, int beatsPerBar) {
    memset(b, 0, sizeof(*b));
    b->audio = audio;
    b->count = count < 0 ? 0 : count > OPX_BEAT_LAYERS ? OPX_BEAT_LAYERS : count;
    b->bpm   = bpm > 0 ? bpm : 120;
    b->beatsPerBar = beatsPerBar > 0 ? beatsPerBar : 4;
    for (int i = 0; i < b->count; i++) {
        b->layers[i] = layers[i];
        b->from[i]   = (float)i / (float)b->count;
        opx_sound_set_group(audio, layers[i], OPX_AUDIO_MUSIC);
        opx_sound_set_looping(audio, layers[i], true);
    }
}

static bool heard(const OPXBeat* b, int layer) { return layer == 0 ? b->from[0] <= b->intensity : b->intensity > b->from[layer]; }

static void fade_layers(OPXBeat* b, float seconds) {
    for (int i = 0; i < b->count; i++) opx_sound_fade(b->audio, b->layers[i], heard(b, i) ? 1.0f : 0.0f, seconds);
}

static void start_in(OPXBeat* b, float fadeSeconds, float inSeconds) {
    for (int i = 0; i < b->count; i++) {
        opx_sound_stop(b->audio, b->layers[i]);
        opx_sound_set_volume(b->audio, b->layers[i], 0);
    }
    opx_sounds_play_together(b->audio, b->layers, b->count, inSeconds);
    b->intensity = b->wanted;
    fade_layers(b, fadeSeconds);
    b->playing = true;
    b->beats   = 0;
    b->last = b->passed = 0;
    b->phase = 0;
    b->next  = NULL;
}

void opx_beat_start(OPXBeat* b, float fadeSeconds) { start_in(b, fadeSeconds, 0); }

void opx_beat_stop(OPXBeat* b, float fadeSeconds) {
    for (int i = 0; i < b->count; i++) opx_sound_stop_faded(b->audio, b->layers[i], fadeSeconds);
    b->playing = false;
    b->next    = NULL;
}

void opx_beat_intensity(OPXBeat* b, float intensity) { b->wanted = opx_clamp01(intensity); }
void opx_beat_switch(OPXBeat* from, OPXBeat* to) { from->next = to; }

void opx_beat_update(OPXBeat* b, float dt) {
    b->beat = b->bar = false;
    if (!b->playing) return;
    const double each = 60.0 / b->bpm;
    // The music itself is the clock. It begins again when it loops; then the time of the frame is used.
    const double at = b->count > 0 ? opx_sound_seconds(b->audio, b->layers[0]) : b->last + dt;
    b->passed += at >= b->last ? at - b->last : dt;
    b->last = at;
    const int beats = (int)(b->passed / each);
    b->phase = (float)(b->passed / each - beats);
    if (beats > b->beats) {
        b->beat = true;
        b->bar  = beats / b->beatsPerBar > b->beats / b->beatsPerBar;
        b->beats = beats;
    }
    if (b->intensity != b->wanted && (b->bar || b->atOnce)) {
        b->intensity = b->wanted;
        fade_layers(b, (float)each);
    }
    if (b->next) {   // told a little ahead, so that it begins right on the bar
        const double bar = each * b->beatsPerBar, left = bar - fmod(b->passed, bar);
        if (left > 0.15) return;
        OPXBeat* to = b->next;
        opx_beat_stop(b, (float)left + 0.05f);
        start_in(to, 0, (float)left);
    }
}
