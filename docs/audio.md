---
title: Audio
nav_order: 6
---

# Audio

Audio uses [miniaudio](https://miniaud.io) (`vendor/miniaudio.h`, implemented once in `src/audio/audio.c`). The API is in [audio.h](https://github.com/gbudjeakp/Opxium/blob/main/include/opxium/audio.h).

## Handles

Sounds are referenced by `OPXSoundHandle`, an index into a fixed table of `OPX_MAX_SOUNDS` (256). `OPX_INVALID_SOUND` is returned on failure, and every call is a no-op on an invalid handle.

## Lifecycle

```c
OPXAudio* audio;
if (!opx_audio_init(&audio)) { /* continue without sound */ }
...
opx_audio_destroy(audio);   // also unloads remaining sounds
```

The engine owns one `OPXAudio*` (`engine->audio`). If audio init fails it is set to `NULL` and the engine continues.

## Loading and playing

```c
OPXSoundHandle music = opx_sound_load(audio, "assets/music.ogg", true);  // stream
OPXSoundHandle beep  = opx_sound_create_tone(audio, 660.0f, 0.18f);       // generated

opx_sound_play(audio, beep);
opx_sound_set_volume(audio, music, 0.5f);
opx_sound_set_looping(audio, music, true);
opx_audio_set_master_volume(audio, 0.7f);
```

- Formats: WAV, MP3, FLAC, OGG. Pass `streaming = true` for long music.
- `opx_sound_create_tone` makes a mono sine with a linear decay and keeps its own PCM copy.
- `opx_sound_play` rewinds a sound that has finished, so one-shots can be replayed.
- Also available: stop, pause, resume, `is_playing`, pitch, and 3D position.

{: .note }
`opx_sound_set_position` sets a 3D position but there is no listener update yet, so spatialization is not meaningful until a camera drives the listener.
