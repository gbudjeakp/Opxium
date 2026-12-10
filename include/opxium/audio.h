#ifndef OPXIUM_AUDIO_H
#define OPXIUM_AUDIO_H

#include "math.h"
#include <stdbool.h>
#include <stdint.h>

#define OPX_MAX_SOUNDS 256

typedef struct OPXSoundHandle { uint32_t id; } OPXSoundHandle;
#define OPX_INVALID_SOUND ((OPXSoundHandle){UINT32_MAX})

typedef struct OPXAudio OPXAudio;

// ── Lifecycle ─────────────────────────────────────────────────────────────────

bool opx_audio_init(OPXAudio** audio);
void opx_audio_destroy(OPXAudio* audio);

// ── Sound loading / unloading ─────────────────────────────────────────────────

// Load a sound file (WAV/MP3/FLAC/OGG). streaming=true for large music files.
OPXSoundHandle opx_sound_load(OPXAudio* audio, const char* filePath, bool streaming);
void           opx_sound_unload(OPXAudio* audio, OPXSoundHandle handle);

// Generate a short sine tone with a decaying envelope (no asset file needed).
OPXSoundHandle opx_sound_create_tone(OPXAudio* audio, float frequencyHz, float durationSeconds);

// ── Playback ──────────────────────────────────────────────────────────────────

void  opx_sound_play(OPXAudio* audio, OPXSoundHandle handle);
void  opx_sound_stop(OPXAudio* audio, OPXSoundHandle handle);
void  opx_sound_pause(OPXAudio* audio, OPXSoundHandle handle);
void  opx_sound_resume(OPXAudio* audio, OPXSoundHandle handle);
bool  opx_sound_is_playing(OPXAudio* audio, OPXSoundHandle handle);

// ── Properties ────────────────────────────────────────────────────────────────

void  opx_sound_set_volume(OPXAudio* audio, OPXSoundHandle handle, float volume); // [0..1]
void  opx_sound_set_pitch(OPXAudio* audio, OPXSoundHandle handle, float pitch);   // 1.0 = normal
void  opx_sound_set_looping(OPXAudio* audio, OPXSoundHandle handle, bool loop);
void  opx_sound_set_position(OPXAudio* audio, OPXSoundHandle handle, Vec3 pos); // 3D spatial

// Master volume for all sounds
void  opx_audio_set_master_volume(OPXAudio* audio, float volume);

#endif // OPXIUM_AUDIO_H
