#ifndef OPXIUM_AUDIO_H
#define OPXIUM_AUDIO_H

#include "math.h"
#include <stdbool.h>
#include <stdint.h>

// How many copies of sounds (opx_sound_play_once, opx_sound_play_at) are heard at the same time.
// When all are busy a new one takes the place of the quietest, or is left out if it is quieter.
#define OPX_MAX_VOICES 64

typedef struct OPXSoundHandle { uint32_t id; } OPXSoundHandle;
#define OPX_INVALID_SOUND ((OPXSoundHandle){UINT32_MAX})

typedef struct OPXAudio OPXAudio;

// Every sound is in one group, and each group has its own volume, for an options screen with
// sliders for music and effects. A sound starts in OPX_AUDIO_EFFECTS; opx_assets_music puts music
// in OPX_AUDIO_MUSIC.
typedef enum {
    OPX_AUDIO_EFFECTS,
    OPX_AUDIO_MUSIC,
    OPX_AUDIO_VOICE,    // people talking
    OPX_AUDIO_UI,       // clicks and beeps of menus
    OPX_AUDIO_GROUPS
} OPXAudioGroup;

// ── Lifecycle ─────────────────────────────────────────────────────────────────

bool opx_audio_init(OPXAudio** audio);
void opx_audio_destroy(OPXAudio* audio);

// The same without a sound card: nothing is heard, and opx_audio_render gives you what would have
// been. For tests and for writing sound to a file. `frames` is the number of left/right pairs at
// 48000 a second.
bool opx_audio_init_silent(OPXAudio** audio);
void opx_audio_render(OPXAudio* audio, float* stereo, uint32_t frames);

// ── Sound loading / unloading ─────────────────────────────────────────────────

// Load a sound file (WAV/MP3/FLAC/OGG). streaming=true for large music files.
OPXSoundHandle opx_sound_load(OPXAudio* audio, const char* filePath, bool streaming);
// A short sound whose file is read on another thread: comes back at once
OPXSoundHandle opx_sound_load_ahead(OPXAudio* audio, const char* filePath);
void           opx_sound_unload(OPXAudio* audio, OPXSoundHandle handle);

// A second sound with the same audio data but its own position, volume and so on: one for every
// torch, say. Streamed sounds cannot be copied.
OPXSoundHandle opx_sound_copy(OPXAudio* audio, OPXSoundHandle handle);

// Generate a short sine tone with a decaying envelope (no asset file needed).
OPXSoundHandle opx_sound_create_tone(OPXAudio* audio, float frequencyHz, float durationSeconds);

// ── Playback ──────────────────────────────────────────────────────────────────

// Plays it, or does nothing if it is playing already. For music and anything you stop again.
void  opx_sound_play(OPXAudio* audio, OPXSoundHandle handle);
// Plays it from the start, over itself if it is still sounding. For coins, shots and footsteps.
void  opx_sound_play_once(OPXAudio* audio, OPXSoundHandle handle);
// The same, coming from a place in the world. Costs nothing when that is too far away to hear.
void  opx_sound_play_at(OPXAudio* audio, OPXSoundHandle handle, Vec3 position);
void  opx_sound_stop(OPXAudio* audio, OPXSoundHandle handle);
void  opx_sound_pause(OPXAudio* audio, OPXSoundHandle handle);
void  opx_sound_resume(OPXAudio* audio, OPXSoundHandle handle);
bool  opx_sound_is_playing(OPXAudio* audio, OPXSoundHandle handle);

// ── Properties ────────────────────────────────────────────────────────────────

void  opx_sound_set_volume(OPXAudio* audio, OPXSoundHandle handle, float volume); // [0..1]
void  opx_sound_set_pitch(OPXAudio* audio, OPXSoundHandle handle, float pitch);   // 1.0 = normal
void  opx_sound_set_looping(OPXAudio* audio, OPXSoundHandle handle, bool loop);
float opx_sound_volume(OPXAudio* audio, OPXSoundHandle handle);

// Fades move a little every frame: the engine calls opx_audio_update (call it yourself without one)
void  opx_audio_update(OPXAudio* audio, float dt);
// Changes its volume smoothly over some seconds (it keeps playing; 0 is silent, not stopped)
void  opx_sound_fade(OPXAudio* audio, OPXSoundHandle handle, float volume, float seconds);
// Starts it from silence, rising to its volume
void  opx_sound_play_faded(OPXAudio* audio, OPXSoundHandle handle, float seconds);
// Fades it out, then stops it
void  opx_sound_stop_faded(OPXAudio* audio, OPXSoundHandle handle, float seconds);

// Groups (copies made by play_once and play_at are in their sound's group)
// One that is playing skips a hundredth of a second when it is moved.
void  opx_sound_set_group(OPXAudio* audio, OPXSoundHandle handle, OPXAudioGroup group);
void  opx_audio_set_group_volume(OPXAudio* audio, OPXAudioGroup group, float volume);   // [0..1]
float opx_audio_group_volume(const OPXAudio* audio, OPXAudioGroup group);

// ── What a whole group sounds like ────────────────────────────────────────────

// Takes the high notes away above this many hertz: 800 is under water or behind a door, 0 takes it off.
// It gets there smoothly.
void  opx_audio_set_filter(OPXAudio* audio, OPXAudioGroup group, float hertz);
// Everything comes back after `seconds` (up to 1), `amount` as loud (0 none, 1 as the sound itself), and
// again and again, each time `decay` as loud as before (0 to 0.9). A cave: 0.35, 0.18, 0.5
void  opx_audio_set_echo(OPXAudio* audio, OPXAudioGroup group, float amount, float seconds, float decay);
// While anything of `loud` plays, `quiet` goes down to this part of its volume, and comes back after.
// Music under talking: opx_audio_duck(audio, OPX_AUDIO_VOICE, OPX_AUDIO_MUSIC, 0.3f). 1 ends it.
void  opx_audio_duck(OPXAudio* audio, OPXAudioGroup loud, OPXAudioGroup quiet, float volume);

// ── What play_once and play_at do with a sound ────────────────────────────────

// Each time a little different: pitch and volume up to this part up or down. 0.08, 0.15 makes footsteps
// that do not sound like a machine.
void  opx_sound_set_variation(OPXAudio* audio, OPXSoundHandle handle, float pitch, float volume);
// At most this many at once; one more ends the one that has played longest. 0: no limit of its own.
void  opx_sound_set_limit(OPXAudio* audio, OPXSoundHandle handle, int most);

// ── Timing ────────────────────────────────────────────────────────────────────

// Starts them at exactly the same moment, from the beginning, this many seconds from now (at least 0.05).
// beat.h is built on it.
void  opx_sounds_play_together(OPXAudio* audio, const OPXSoundHandle* handles, int count, float inSeconds);
float opx_sound_seconds(OPXAudio* audio, OPXSoundHandle handle);   // how far into it it is

// ── Sound with a place ────────────────────────────────────────────────────────
//
// A sound that was given a position is quieter further away and comes from the left or the right
// speaker. One that was not is the same everywhere, which is what music and menus want.
//
// The engine puts the ears where the camera looks: near the middle of the screen a sound has its
// full volume, and a whole screen's width from the middle there is silence. To decide that
// yourself, for example to put the ears at the hero, set engine->listenerFollowsCamera to false
// and call opx_audio_set_listener each frame, starting from opx_listener_from_camera if you like.

void  opx_sound_set_position(OPXAudio* audio, OPXSoundHandle handle, Vec3 position);
void  opx_sound_clear_position(OPXAudio* audio, OPXSoundHandle handle);   // everywhere again
// How far this one carries, in world units: full volume up to `fullRange`, nothing from
// `silentRange`. A waterfall carries further than a cricket. 0, 0 goes back to the listener's.
void  opx_sound_set_range(OPXAudio* audio, OPXSoundHandle handle, float fullRange, float silentRange);

typedef struct {
    Vec3  position;
    Vec3  right;         // the direction that is heard on the right
    float fullRange;     // for sounds without a range of their own
    float silentRange;
} OPXListener;

struct OPXCamera;
OPXListener opx_listener_from_camera(const struct OPXCamera* camera);
void        opx_audio_set_listener(OPXAudio* audio, OPXListener listener);
OPXListener opx_audio_listener(const OPXAudio* audio);

// How loud something would be there, from 0 to 1
float       opx_audio_loudness(const OPXAudio* audio, Vec3 position);

// ── Global ────────────────────────────────────────────────────────────────────

void  opx_audio_set_master_volume(OPXAudio* audio, float volume);

#endif // OPXIUM_AUDIO_H
