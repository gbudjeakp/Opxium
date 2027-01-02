#ifndef OPXIUM_BEAT_H
#define OPXIUM_BEAT_H

#include "audio.h"

// Music that follows the game: layers that come in with the danger, changes that wait for the bar, and a
// clock that tells when a beat falls.
//
//   OPXSoundHandle parts[] = {opx_assets_music(engine, "calm.ogg"), opx_assets_music(engine, "drums.ogg"), opx_assets_music(engine, "brass.ogg")};
//   opx_beat_make(&fight, engine->audio, parts, 3, 120, 4);       // three files of one length, 120 beats a minute, 4 to a bar
//   opx_beat_start(&fight, 1);
//   every frame:  opx_beat_intensity(&fight, danger);             // 0 only the first part, 1 all of them
//                 opx_beat_update(&fight, dt);
//                 if (fight.beat) pulse();
//   opx_beat_switch(&calm, &fight);                               // at the next bar

#define OPX_BEAT_LAYERS 8

typedef struct OPXBeat {
    OPXAudio*      audio;
    OPXSoundHandle layers[OPX_BEAT_LAYERS];
    float          from[OPX_BEAT_LAYERS];   // heard from this intensity; to begin with spread evenly
    int            count;
    float          bpm;
    int            beatsPerBar;
    float          intensity, wanted;
    bool           playing;
    bool           atOnce;       // the intensity does not wait for the bar
    // The clock, set by opx_beat_update
    bool           beat, bar;    // one fell since the last update
    int            beats;        // since the start
    float          phase;        // 0 to 1 through this beat
    double         last, passed;
    struct OPXBeat* next;
} OPXBeat;

void opx_beat_make(OPXBeat* b, OPXAudio* audio, const OPXSoundHandle* layers, int count, float bpm, int beatsPerBar);
void opx_beat_start(OPXBeat* b, float fadeSeconds);
void opx_beat_stop(OPXBeat* b, float fadeSeconds);
void opx_beat_intensity(OPXBeat* b, float intensity);   // 0 to 1
void opx_beat_switch(OPXBeat* from, OPXBeat* to);       // at the next bar of `from`; update both
void opx_beat_update(OPXBeat* b, float dt);

#endif // OPXIUM_BEAT_H
