// miniaudio implementation — compiled exactly once here.
// stb_vorbis goes first: miniaudio only decodes OGG (Kenney's sound packs use it) when it is present.
#include "../../vendor/stb_vorbis.c"
#define MINIAUDIO_IMPLEMENTATION
#include "../../vendor/miniaudio.h"

#include "opxium/audio.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

// ── Internal structs ──────────────────────────────────────────────────────────

typedef struct {
    ma_sound        sound;
    ma_audio_buffer buffer; // backing PCM for generated sounds
    bool            hasBuffer;
    bool            loaded;
} OPXSoundSlot;

struct OPXAudio {
    ma_engine    engine;
    OPXSoundSlot sounds[OPX_MAX_SOUNDS];
    uint32_t     nextSlot;
    bool         initialized;
};

// ── Helpers ───────────────────────────────────────────────────────────────────

static inline bool handle_valid(OPXAudio* audio, OPXSoundHandle h) {
    return h.id < OPX_MAX_SOUNDS && audio->sounds[h.id].loaded;
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

bool opx_audio_init(OPXAudio** outAudio) {
    OPXAudio* audio = calloc(1, sizeof(OPXAudio));
    if (!audio) return false;

    ma_engine_config cfg = ma_engine_config_init();
    if (ma_engine_init(&cfg, &audio->engine) != MA_SUCCESS) {
        fprintf(stderr, "[Opxium Audio] Failed to initialize audio engine\n");
        free(audio);
        return false;
    }

    audio->initialized = true;
    printf("[Opxium Audio] Audio engine initialized\n");
    *outAudio = audio;
    return true;
}

void opx_audio_destroy(OPXAudio* audio) {
    if (!audio) return;
    for (uint32_t i = 0; i < OPX_MAX_SOUNDS; i++) {
        if (audio->sounds[i].loaded) opx_sound_unload(audio, (OPXSoundHandle){i});
    }
    ma_engine_uninit(&audio->engine);
    free(audio);
}

// ── Loading ───────────────────────────────────────────────────────────────────

OPXSoundHandle opx_sound_load(OPXAudio* audio, const char* filePath, bool streaming) {
    if (!audio || !audio->initialized) return OPX_INVALID_SOUND;

    // Find a free slot
    for (uint32_t i = 0; i < OPX_MAX_SOUNDS; i++) {
        uint32_t slot = (audio->nextSlot + i) % OPX_MAX_SOUNDS;
        if (!audio->sounds[slot].loaded) {
            ma_uint32 flags = streaming ? MA_SOUND_FLAG_STREAM : 0;
            if (ma_sound_init_from_file(&audio->engine, filePath, flags,
                                        NULL, NULL, &audio->sounds[slot].sound) != MA_SUCCESS) {
                fprintf(stderr, "[Opxium Audio] Failed to load: %s\n", filePath);
                return OPX_INVALID_SOUND;
            }
            audio->sounds[slot].loaded = true;
            audio->nextSlot = (slot + 1) % OPX_MAX_SOUNDS;
            return (OPXSoundHandle){slot};
        }
    }

    fprintf(stderr, "[Opxium Audio] Sound slot limit reached (%u)\n", OPX_MAX_SOUNDS);
    return OPX_INVALID_SOUND;
}

void opx_sound_unload(OPXAudio* audio, OPXSoundHandle handle) {
    if (!handle_valid(audio, handle)) return;
    OPXSoundSlot* slot = &audio->sounds[handle.id];
    ma_sound_uninit(&slot->sound);
    if (slot->hasBuffer) {
        ma_audio_buffer_uninit(&slot->buffer);
        slot->hasBuffer = false;
    }
    slot->loaded = false;
}

OPXSoundHandle opx_sound_create_tone(OPXAudio* audio, float frequencyHz, float durationSeconds) {
    if (!audio || !audio->initialized) return OPX_INVALID_SOUND;

    const ma_uint32 sampleRate = 44100;
    ma_uint64 frames = (ma_uint64)(durationSeconds * (float)sampleRate);
    if (frames == 0) return OPX_INVALID_SOUND;

    float* pcm = malloc((size_t)frames * sizeof(float));
    if (!pcm) return OPX_INVALID_SOUND;
    for (ma_uint64 i = 0; i < frames; i++) {
        float t = (float)i / (float)sampleRate;
        float envelope = 1.0f - (float)i / (float)frames;
        pcm[i] = 0.4f * envelope * sinf(2.0f * 3.14159265f * frequencyHz * t);
    }

    for (uint32_t i = 0; i < OPX_MAX_SOUNDS; i++) {
        uint32_t idx = (audio->nextSlot + i) % OPX_MAX_SOUNDS;
        OPXSoundSlot* slot = &audio->sounds[idx];
        if (slot->loaded) continue;

        ma_audio_buffer_config cfg = ma_audio_buffer_config_init(ma_format_f32, 1, frames, pcm, NULL);
        cfg.sampleRate = sampleRate;
        if (ma_audio_buffer_init(&cfg, &slot->buffer) != MA_SUCCESS) break;
        if (ma_sound_init_from_data_source(&audio->engine, &slot->buffer, 0, NULL, &slot->sound) != MA_SUCCESS) {
            ma_audio_buffer_uninit(&slot->buffer);
            break;
        }
        free(pcm); // audio buffer keeps its own copy
        slot->hasBuffer = true;
        slot->loaded    = true;
        audio->nextSlot = (idx + 1) % OPX_MAX_SOUNDS;
        return (OPXSoundHandle){idx};
    }

    free(pcm);
    fprintf(stderr, "[Opxium Audio] Failed to create tone\n");
    return OPX_INVALID_SOUND;
}

// ── Playback ──────────────────────────────────────────────────────────────────

void opx_sound_play(OPXAudio* audio, OPXSoundHandle handle) {
    if (!handle_valid(audio, handle)) return;
    ma_sound* sound = &audio->sounds[handle.id].sound;
    // Finished one-shot sounds must be rewound to play again
    if (ma_sound_at_end(sound)) ma_sound_seek_to_pcm_frame(sound, 0);
    ma_sound_start(sound);
}

void opx_sound_stop(OPXAudio* audio, OPXSoundHandle handle) {
    if (handle_valid(audio, handle)) {
        ma_sound_stop(&audio->sounds[handle.id].sound);
        ma_sound_seek_to_pcm_frame(&audio->sounds[handle.id].sound, 0);
    }
}

void opx_sound_pause(OPXAudio* audio, OPXSoundHandle handle) {
    if (handle_valid(audio, handle))
        ma_sound_stop(&audio->sounds[handle.id].sound);
}

void opx_sound_resume(OPXAudio* audio, OPXSoundHandle handle) {
    if (handle_valid(audio, handle))
        ma_sound_start(&audio->sounds[handle.id].sound);
}

bool opx_sound_is_playing(OPXAudio* audio, OPXSoundHandle handle) {
    if (!handle_valid(audio, handle)) return false;
    return ma_sound_is_playing(&audio->sounds[handle.id].sound);
}

// ── Properties ────────────────────────────────────────────────────────────────

void opx_sound_set_volume(OPXAudio* audio, OPXSoundHandle handle, float volume) {
    if (handle_valid(audio, handle))
        ma_sound_set_volume(&audio->sounds[handle.id].sound, volume);
}

void opx_sound_set_pitch(OPXAudio* audio, OPXSoundHandle handle, float pitch) {
    if (handle_valid(audio, handle))
        ma_sound_set_pitch(&audio->sounds[handle.id].sound, pitch);
}

void opx_sound_set_looping(OPXAudio* audio, OPXSoundHandle handle, bool loop) {
    if (handle_valid(audio, handle))
        ma_sound_set_looping(&audio->sounds[handle.id].sound, loop ? MA_TRUE : MA_FALSE);
}

void opx_sound_set_position(OPXAudio* audio, OPXSoundHandle handle, Vec3 pos) {
    if (handle_valid(audio, handle))
        ma_sound_set_position(&audio->sounds[handle.id].sound, pos.x, pos.y, pos.z);
}

void opx_audio_set_master_volume(OPXAudio* audio, float volume) {
    if (audio && audio->initialized)
        ma_engine_set_volume(&audio->engine, volume);
}
