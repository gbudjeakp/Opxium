// miniaudio implementation — compiled exactly once here.
// stb_vorbis goes first: miniaudio only decodes OGG (Kenney's sound packs use it) when it is present.
#include "../../vendor/stb_vorbis.c"
#undef L   // the headers of Windows use these letters for other things
#undef C
#undef R
#define MINIAUDIO_IMPLEMENTATION
#include "../../vendor/miniaudio.h"
#undef near   // these too
#undef far

#include "opxium/audio.h"
#include "opxium/camera.h"
#include <math.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define SAMPLE_RATE 48000

// ── Internal structs ──────────────────────────────────────────────────────────

// miniaudio keeps the address of a sound, so a slot is allocated once and never moves
typedef struct {
    ma_sound            sound;
    ma_audio_buffer_ref tone;      // plays `pcm`
    float*              pcm;       // generated sounds only; a copy has its own
    ma_uint64           pcmFrames;
    bool                loaded, streamed, placed;
    int                 group;     // OPXAudioGroup; 0 (effects) is where a sound starts
    bool                fading, stopAtEnd;   // see opx_audio_update
    bool                volumeSet;           // volume below was given; otherwise it is 1
    float               volume;              // its own; what is heard is this times its group's
    float               fadeTarget, fadeSpeed, restore;
    Vec3                position;
    float               fullRange, silentRange;   // 0 = the listener's
    float               varyPitch, varyVolume;    // see opx_sound_set_variation
    int                 most;                     // see opx_sound_set_limit
} OPXSoundSlot;

// A copy that plays once and is then free for the next one
typedef struct {
    OPXSoundSlot slot;
    uint32_t     source;           // the sound it is a copy of
    uint64_t     number;           // they are numbered as they start
} Voice;

#define BUS_CHANNELS 8

// Every sound of a group goes through one of these on its way out. What is set here is read on the
// thread that makes the sound.
typedef struct {
    ma_node_base     node;         // first, as miniaudio wants it
    _Atomic float    hertz;        // 0: no filter
    _Atomic float    amount, seconds, decay;
    _Atomic(float*)  ring;         // the last second, made when an echo is first asked for
    ma_uint32        channels, rate, at;
    float            now;          // the filter moves towards `hertz`
    float            wet;
    float            state[2][BUS_CHANNELS];
} Bus;

struct OPXAudio {
    ma_engine      engine;
    OPXSoundSlot** sounds;         // grows; an unloaded slot is used again
    uint32_t       soundCount, soundCapacity;
    Voice          voices[OPX_MAX_VOICES];
    OPXListener    listener;
    float          groupVolume[OPX_AUDIO_GROUPS];
    Bus            buses[OPX_AUDIO_GROUPS];
    struct { int loud; float volume, now; } duck[OPX_AUDIO_GROUPS];   // `loud` is 1 + the group; 0 none
    uint64_t       started;        // voices so far
    uint32_t       random;
};

// ── Helpers ───────────────────────────────────────────────────────────────────

static OPXSoundSlot* slot_of(const OPXAudio* audio, OPXSoundHandle h) {
    return audio && h.id < audio->soundCount && audio->sounds[h.id]->loaded ? audio->sounds[h.id] : NULL;
}

// A slot to load into, or NULL if memory runs out
static OPXSoundSlot* free_slot(OPXAudio* audio, uint32_t* id) {
    for (uint32_t i = 0; i < audio->soundCount; i++)
        if (!audio->sounds[i]->loaded) { *id = i; return audio->sounds[i]; }
    if (audio->soundCount == audio->soundCapacity) {
        uint32_t bigger = audio->soundCapacity ? audio->soundCapacity * 2 : 32;
        OPXSoundSlot** grown = realloc(audio->sounds, bigger * sizeof(*grown));
        if (!grown) return NULL;
        audio->sounds = grown;
        audio->soundCapacity = bigger;
    }
    OPXSoundSlot* slot = calloc(1, sizeof(*slot));
    if (!slot) return NULL;
    *id = audio->soundCount;
    audio->sounds[audio->soundCount++] = slot;
    return slot;
}

static void unload_slot(OPXSoundSlot* slot) {
    if (!slot->loaded) return;
    ma_sound_uninit(&slot->sound);
    if (slot->pcm) ma_audio_buffer_ref_uninit(&slot->tone);
    if (slot->pcmFrames) free(slot->pcm);   // 0 for a voice, which borrows it
    memset(slot, 0, sizeof(*slot));
}

// A sound's own volume, and what is heard: that times its group's. (Groups are kept here rather
// than with miniaudio's sound groups, whose sounds stop following their own volume once sounds
// have been moved between groups.)
static float get_vol(const OPXSoundSlot* slot) { return slot->volumeSet ? slot->volume : 1.0f; }

static void set_vol(OPXAudio* audio, OPXSoundSlot* slot, float volume) {
    slot->volume = fmaxf(volume, 0.0f);
    slot->volumeSet = true;
    ma_sound_set_volume(&slot->sound, slot->volume * audio->groupVolume[slot->group] * audio->duck[slot->group].now);
}

static void route(OPXAudio* audio, OPXSoundSlot* slot, int group) {
    if (group < 0 || group >= OPX_AUDIO_GROUPS) group = OPX_AUDIO_EFFECTS;
    slot->group = group;
    ma_node_attach_output_bus(&slot->sound, 0, &audio->buses[group], 0);
    set_vol(audio, slot, get_vol(slot));
}

static bool start_tone(OPXAudio* audio, OPXSoundSlot* slot, float* pcm, ma_uint64 frames) {
    if (ma_audio_buffer_ref_init(ma_format_f32, 1, pcm, frames, &slot->tone) != MA_SUCCESS) return false;
    slot->tone.sampleRate = SAMPLE_RATE;
    if (ma_sound_init_from_data_source(&audio->engine, &slot->tone, MA_SOUND_FLAG_NO_SPATIALIZATION, NULL,
                                       &slot->sound) != MA_SUCCESS) {
        ma_audio_buffer_ref_uninit(&slot->tone);
        return false;
    }
    slot->pcm = pcm;
    slot->loaded = true;
    return true;
}

// Makes `slot` play the same audio as `source`. A generated sound only borrows its samples.
static bool copy_slot(OPXAudio* audio, const OPXSoundSlot* source, OPXSoundSlot* slot) {
    if (source->streamed) return false;
    if (source->pcm) {
        ma_uint64 frames = source->tone.sizeInFrames;
        if (!start_tone(audio, slot, source->pcm, frames)) return false;
    } else if (ma_sound_init_copy(&audio->engine, &source->sound, MA_SOUND_FLAG_NO_SPATIALIZATION, NULL,
                                  &slot->sound) != MA_SUCCESS) {
        return false;
    }
    slot->loaded = true;
    route(audio, slot, source->group);
    return true;
}

// ── Filter and echo ───────────────────────────────────────────────────────────

static void bus_process(ma_node* node, const float** in, ma_uint32* framesIn, float** out, ma_uint32* framesOut) {
    Bus* b = (Bus*)node;
    const ma_uint32 frames = *framesOut, channels = b->channels;
    const float* from = in && framesIn && *framesIn >= frames ? in[0] : NULL;
    float* to = out[0];
    if (from) memcpy(to, from, sizeof(float) * frames * channels);
    else memset(to, 0, sizeof(float) * frames * channels);

    const float hertz = atomic_load_explicit(&b->hertz, memory_order_relaxed), open = (float)b->rate * 0.45f;
    const float wanted = hertz > 0 && hertz < open ? hertz : open;
    if (b->now == 0) b->now = open;
    if (wanted < open || b->now < open * 0.98f) {
        // A tenth of a second to get there, by ear and not by number
        const float steps = (float)frames / ((float)b->rate * 0.1f);
        b->now *= powf(wanted / b->now, fminf(steps * 3.0f, 1.0f));
        const float k = 1.0f - expf(-2.0f * 3.14159265f * b->now / (float)b->rate);
        for (ma_uint32 i = 0; i < frames * channels; i++) {
            float* s = &b->state[0][i % channels];
            float* t = &b->state[1][i % channels];
            *s += (to[i] - *s) * k;
            *t += (*s - *t) * k;
            to[i] = *t;
        }
    } else {
        b->now = open;
        for (ma_uint32 c = 0; frames > 0 && c < channels; c++) b->state[0][c] = b->state[1][c] = to[(frames - 1) * channels + c];
    }

    float* ring = atomic_load_explicit(&b->ring, memory_order_acquire);
    if (!ring) return;
    const float amount = atomic_load_explicit(&b->amount, memory_order_relaxed), decay = atomic_load_explicit(&b->decay, memory_order_relaxed);
    ma_uint32 back = (ma_uint32)(atomic_load_explicit(&b->seconds, memory_order_relaxed) * (float)b->rate);
    if (back < 1) back = 1;
    if (back > b->rate) back = b->rate;
    const float step = 1.0f / ((float)b->rate * 0.05f);
    for (ma_uint32 i = 0; i < frames; i++) {
        b->wet += fmaxf(-step, fminf(step, amount - b->wet));
        const ma_uint32 then = (b->at + b->rate + 1 - back) % (b->rate + 1);
        for (ma_uint32 c = 0; c < channels; c++) {
            const float past = ring[then * channels + c];
            ring[b->at * channels + c] = to[i * channels + c] + past * decay;
            to[i * channels + c] += past * b->wet;
        }
        b->at = (b->at + 1) % (b->rate + 1);
    }
}

// Also called when nothing plays, so that an echo can die away
static ma_node_vtable busVtable = {bus_process, NULL, 1, 1, MA_NODE_FLAG_CONTINUOUS_PROCESSING | MA_NODE_FLAG_ALLOW_NULL_INPUT};

static bool make_bus(ma_engine* engine, Bus* b) {
    b->channels = ma_engine_get_channels(engine);
    b->rate     = ma_engine_get_sample_rate(engine);
    if (b->channels > BUS_CHANNELS) return false;
    ma_node_config config = ma_node_config_init();
    config.vtable          = &busVtable;
    config.pInputChannels  = &b->channels;
    config.pOutputChannels = &b->channels;
    if (ma_node_init(ma_engine_get_node_graph(engine), &config, NULL, &b->node) != MA_SUCCESS) return false;
    return ma_node_attach_output_bus(&b->node, 0, ma_engine_get_endpoint(engine), 0) == MA_SUCCESS;
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

static bool start_audio(OPXAudio** outAudio, bool silent) {
    OPXAudio* audio = calloc(1, sizeof(OPXAudio));
    if (!audio) return false;

    ma_engine_config cfg = ma_engine_config_init();
    if (silent) {
        cfg.noDevice   = MA_TRUE;
        cfg.channels   = 2;
        cfg.sampleRate = SAMPLE_RATE;
    }
    if (ma_engine_init(&cfg, &audio->engine) != MA_SUCCESS) {
        fprintf(stderr, "[Opxium Audio] Failed to initialize audio engine\n");
        free(audio);
        return false;
    }
    opx_audio_set_listener(audio, (OPXListener){{{0, 0, 0}}, {{1, 0, 0}}, 320.0f, 1280.0f});
    audio->random = 1;
    for (int i = 0; i < OPX_AUDIO_GROUPS; i++) {
        audio->groupVolume[i] = 1.0f;
        audio->duck[i].now = audio->duck[i].volume = 1.0f;
        if (make_bus(&audio->engine, &audio->buses[i])) continue;
        fprintf(stderr, "[Opxium Audio] Failed to initialize the sound groups\n");
        while (i-- > 0) ma_node_uninit(&audio->buses[i].node, NULL);
        ma_engine_uninit(&audio->engine);
        free(audio);
        return false;
    }
    *outAudio = audio;
    return true;
}

bool opx_audio_init(OPXAudio** outAudio) {
    if (!start_audio(outAudio, false)) return false;
    printf("[Opxium Audio] Audio engine initialized\n");
    return true;
}

bool opx_audio_init_silent(OPXAudio** outAudio) { return start_audio(outAudio, true); }

void opx_audio_render(OPXAudio* audio, float* stereo, uint32_t frames) {
    memset(stereo, 0, (size_t)frames * 2 * sizeof(float));
    if (audio) ma_engine_read_pcm_frames(&audio->engine, stereo, frames, NULL);
}

void opx_audio_destroy(OPXAudio* audio) {
    if (!audio) return;
    for (int i = 0; i < OPX_MAX_VOICES; i++) unload_slot(&audio->voices[i].slot);
    for (uint32_t i = 0; i < audio->soundCount; i++) {
        unload_slot(audio->sounds[i]);
        free(audio->sounds[i]);
    }
    free(audio->sounds);
    for (int i = 0; i < OPX_AUDIO_GROUPS; i++) {
        ma_node_uninit(&audio->buses[i].node, NULL);
        free(audio->buses[i].ring);
    }
    ma_engine_uninit(&audio->engine);
    free(audio);
}

// ── Loading ───────────────────────────────────────────────────────────────────

static OPXSoundHandle load(OPXAudio* audio, const char* filePath, bool streaming, bool ahead) {
    uint32_t id;
    OPXSoundSlot* slot = audio ? free_slot(audio, &id) : NULL;
    if (!slot) return OPX_INVALID_SOUND;

    // Checked here because miniaudio reads memory it has just freed when a file is missing
    FILE* file = fopen(filePath, "rb");
    if (!file) {
        fprintf(stderr, "[Opxium Audio] There is no file %s\n", filePath);
        return OPX_INVALID_SOUND;
    }
    fclose(file);

    ma_uint32 flags = MA_SOUND_FLAG_NO_SPATIALIZATION | (streaming ? MA_SOUND_FLAG_STREAM : 0) | (ahead ? MA_SOUND_FLAG_DECODE | MA_SOUND_FLAG_ASYNC : 0);
    if (ma_sound_init_from_file(&audio->engine, filePath, flags, NULL, NULL, &slot->sound) != MA_SUCCESS) {
        fprintf(stderr, "[Opxium Audio] Failed to load: %s\n", filePath);
        return OPX_INVALID_SOUND;
    }
    slot->loaded   = true;
    slot->streamed = streaming;
    route(audio, slot, OPX_AUDIO_EFFECTS);
    return (OPXSoundHandle){id};
}

OPXSoundHandle opx_sound_load(OPXAudio* audio, const char* filePath, bool streaming) { return load(audio, filePath, streaming, false); }
OPXSoundHandle opx_sound_load_ahead(OPXAudio* audio, const char* filePath) { return load(audio, filePath, false, true); }

void opx_sound_unload(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    for (int i = 0; i < OPX_MAX_VOICES; i++)
        if (audio->voices[i].slot.loaded && audio->voices[i].source == handle.id) unload_slot(&audio->voices[i].slot);
    unload_slot(slot);
}

static OPXSoundHandle add_tone(OPXAudio* audio, float* pcm, ma_uint64 frames) {
    uint32_t id;
    OPXSoundSlot* slot = pcm ? free_slot(audio, &id) : NULL;
    if (!slot || !start_tone(audio, slot, pcm, frames)) {
        fprintf(stderr, "[Opxium Audio] Failed to create tone\n");
        free(pcm);
        return OPX_INVALID_SOUND;
    }
    slot->pcmFrames = frames;
    route(audio, slot, OPX_AUDIO_EFFECTS);
    return (OPXSoundHandle){id};
}

OPXSoundHandle opx_sound_create_tone(OPXAudio* audio, float frequencyHz, float durationSeconds) {
    ma_uint64 frames = durationSeconds > 0.0f ? (ma_uint64)(durationSeconds * (float)SAMPLE_RATE) : 0;
    if (!audio || frames == 0) return OPX_INVALID_SOUND;

    float* pcm = malloc((size_t)frames * sizeof(float));
    for (ma_uint64 i = 0; pcm && i < frames; i++) {
        float t = (float)i / (float)SAMPLE_RATE;
        float envelope = 1.0f - (float)i / (float)frames;
        pcm[i] = 0.4f * envelope * sinf(2.0f * 3.14159265f * frequencyHz * t);
    }
    return add_tone(audio, pcm, frames);
}

OPXSoundHandle opx_sound_copy(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* source = slot_of(audio, handle);
    if (!source) return OPX_INVALID_SOUND;
    if (source->streamed) {
        fprintf(stderr, "[Opxium Audio] A streamed sound cannot be copied; load it a second time\n");
        return OPX_INVALID_SOUND;
    }
    OPXSoundHandle made = OPX_INVALID_SOUND;
    if (source->pcm) {
        size_t bytes = (size_t)source->pcmFrames * sizeof(float);
        float* pcm = malloc(bytes);
        if (pcm) memcpy(pcm, source->pcm, bytes);
        made = add_tone(audio, pcm, source->pcmFrames);
    } else {
        uint32_t id;
        OPXSoundSlot* slot = free_slot(audio, &id);
        if (slot && copy_slot(audio, source, slot)) made = (OPXSoundHandle){id};
    }
    OPXSoundSlot* slot = slot_of(audio, made);
    if (!slot) return OPX_INVALID_SOUND;
    slot->fullRange   = source->fullRange;
    slot->silentRange = source->silentRange;
    slot->varyPitch   = source->varyPitch;
    slot->varyVolume  = source->varyVolume;
    slot->most        = source->most;
    route(audio, slot, source->group);
    set_vol(audio, slot, get_vol(source));
    ma_sound_set_pitch(&slot->sound, ma_sound_get_pitch(&source->sound));
    ma_sound_set_looping(&slot->sound, ma_sound_is_looping(&source->sound));
    return made;
}

// ── Listener ──────────────────────────────────────────────────────────────────

// The ears hover in front of the picture, so that a sound passing the middle moves from one
// speaker to the other little by little instead of jumping
static float ear_distance(float fullRange) { return fullRange * 0.5f; }

static float loudness(const OPXAudio* audio, Vec3 position, float fullRange, float silentRange) {
    Vec3 d = vec3_sub(position, audio->listener.position);
    d.z -= ear_distance(fullRange);
    float gain = (silentRange - vec3_len(d)) / (silentRange - fullRange);
    return fmaxf(0.0f, fminf(1.0f, gain));
}

static void slot_ranges(const OPXAudio* audio, const OPXSoundSlot* slot, float* fullRange, float* silentRange) {
    bool own = slot->silentRange > 0.0f;
    *fullRange   = own ? slot->fullRange : audio->listener.fullRange;
    *silentRange = own ? slot->silentRange : audio->listener.silentRange;
}

// There is one pair of ears for all sounds. A sound with a range of its own is moved a little
// towards them instead, so that it has the distance that suits it.
static void send_position(const OPXAudio* audio, OPXSoundSlot* slot) {
    float fullRange, silentRange;
    slot_ranges(audio, slot, &fullRange, &silentRange);
    float closer = ear_distance(audio->listener.fullRange) - ear_distance(fullRange);
    ma_sound_set_position(&slot->sound, slot->position.x, slot->position.y, slot->position.z + closer);
}

static void place(const OPXAudio* audio, OPXSoundSlot* slot) {
    float fullRange, silentRange;
    slot_ranges(audio, slot, &fullRange, &silentRange);
    ma_sound_set_attenuation_model(&slot->sound, ma_attenuation_model_linear);
    ma_sound_set_min_distance(&slot->sound, fullRange);
    ma_sound_set_max_distance(&slot->sound, silentRange);
    // Straight ahead both speakers play at 0.7, which together is as loud as one at 1
    ma_sound_set_directional_attenuation_factor(&slot->sound, 0.6f);
    send_position(audio, slot);
    ma_sound_set_spatialization_enabled(&slot->sound, MA_TRUE);
}

OPXListener opx_listener_from_camera(const OPXCamera* camera) {
    float width = camera->zoom > 0.0f ? camera->viewW / camera->zoom : camera->viewW;   // in world units
    OPXListener l = {{{camera->position.x, camera->position.y, 0}}, {{1, 0, 0}}, width * 0.25f, width};
    // On a diamond grid the right of the screen is one step along X and one back along Y
    if (camera->projection == OPX_PROJ_ISO) l.right = vec3(0.70710678f, -0.70710678f, 0);
    return l;
}

void opx_audio_set_listener(OPXAudio* audio, OPXListener l) {
    if (!audio) return;
    if (!(l.fullRange > 0.0f)) l.fullRange = 1.0f;
    if (!(l.silentRange > l.fullRange)) l.silentRange = l.fullRange + 1.0f;
    bool ranges = l.fullRange != audio->listener.fullRange || l.silentRange != audio->listener.silentRange;
    audio->listener = l;

    // Looking at the picture from the front. "Up" is whatever makes `right` come out on the right.
    Vec3 forward = vec3(0, 0, -1), up = vec3_cross(vec3_norm(l.right), forward);
    ma_engine_listener_set_position(&audio->engine, 0, l.position.x, l.position.y, l.position.z + ear_distance(l.fullRange));
    ma_engine_listener_set_direction(&audio->engine, 0, forward.x, forward.y, forward.z);
    ma_engine_listener_set_world_up(&audio->engine, 0, up.x, up.y, up.z);

    if (!ranges) return;
    for (uint32_t i = 0; i < audio->soundCount; i++)
        if (audio->sounds[i]->loaded && audio->sounds[i]->placed) place(audio, audio->sounds[i]);
    for (int i = 0; i < OPX_MAX_VOICES; i++)
        if (audio->voices[i].slot.loaded && audio->voices[i].slot.placed) place(audio, &audio->voices[i].slot);
}

OPXListener opx_audio_listener(const OPXAudio* audio) {
    return audio ? audio->listener : (OPXListener){0};
}

float opx_audio_loudness(const OPXAudio* audio, Vec3 position) {
    return audio ? loudness(audio, position, audio->listener.fullRange, audio->listener.silentRange) : 0.0f;
}

// ── Playback ──────────────────────────────────────────────────────────────────

void opx_sound_play(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    // Finished one-shot sounds must be rewound to play again
    if (ma_sound_at_end(&slot->sound)) ma_sound_seek_to_pcm_frame(&slot->sound, 0);
    ma_sound_start(&slot->sound);
}

static float voice_loudness(const OPXAudio* audio, const OPXSoundSlot* slot) {
    float volume = ma_sound_get_volume(&slot->sound), fullRange, silentRange;
    if (!slot->placed) return volume;
    slot_ranges(audio, slot, &fullRange, &silentRange);
    return volume * loudness(audio, slot->position, fullRange, silentRange);
}

static float vary(OPXAudio* audio, float part) {   // around 1
    audio->random = audio->random * 1664525u + 1013904223u;
    return 1.0f + part * ((float)(audio->random >> 8) / 8388608.0f - 1.0f);
}

static void play_voice(OPXAudio* audio, OPXSoundHandle handle, const Vec3* position) {
    OPXSoundSlot* source = slot_of(audio, handle);
    if (!source) return;
    OPXSoundSlot wanted = {.placed = position != NULL, .fullRange = source->fullRange, .silentRange = source->silentRange};
    if (position) wanted.position = *position;
    float volume = get_vol(source) * audio->groupVolume[source->group], loud = volume;
    if (position) {
        float fullRange, silentRange;
        slot_ranges(audio, &wanted, &fullRange, &silentRange);
        loud *= loudness(audio, *position, fullRange, silentRange);
        if (loud <= 0.0f) return;   // nobody would hear it
    }
    if (source->streamed) {         // there is only one of it
        opx_sound_stop(audio, handle);
        if (position) opx_sound_set_position(audio, handle, *position);
        opx_sound_play(audio, handle);
        return;
    }

    if (source->most > 0) {
        Voice* oldest = NULL;
        int playing = 0;
        for (int i = 0; i < OPX_MAX_VOICES; i++) {
            Voice* v = &audio->voices[i];
            if (!v->slot.loaded || v->source != handle.id || !ma_sound_is_playing(&v->slot.sound)) continue;
            playing++;
            if (!oldest || v->number < oldest->number) oldest = v;
        }
        if (playing >= source->most) ma_sound_stop(&oldest->slot.sound);   // and is used again just below
    }

    // Best is a finished copy of the same sound, then an unused or any finished one, then the quietest
    Voice* use = NULL;
    Voice* quietest = NULL;
    float least = loud;
    for (int i = 0; i < OPX_MAX_VOICES; i++) {
        Voice* v = &audio->voices[i];
        if (!v->slot.loaded || !ma_sound_is_playing(&v->slot.sound)) {
            bool same = v->slot.loaded && v->source == handle.id;
            if (same || !use) use = v;
            if (same) break;
            continue;
        }
        float l = voice_loudness(audio, &v->slot);
        if (l < least) { least = l; quietest = v; }
    }
    if (!use) use = quietest;
    if (!use) return;

    OPXSoundSlot* slot = &use->slot;
    if (!slot->loaded || use->source != handle.id) {
        unload_slot(slot);
        if (!copy_slot(audio, source, slot)) return;
        use->source = handle.id;
    }
    ma_sound_stop(&slot->sound);
    slot->placed      = wanted.placed;
    slot->position    = wanted.position;
    slot->fullRange   = wanted.fullRange;
    slot->silentRange = wanted.silentRange;
    if (slot->placed) place(audio, slot);
    else ma_sound_set_spatialization_enabled(&slot->sound, MA_FALSE);
    use->number = ++audio->started;
    slot->group = source->group;
    set_vol(audio, slot, get_vol(source) * vary(audio, source->varyVolume));
    ma_sound_set_pitch(&slot->sound, ma_sound_get_pitch(&source->sound) * fmaxf(vary(audio, source->varyPitch), 0.01f));
    ma_sound_set_looping(&slot->sound, MA_FALSE);
    ma_sound_seek_to_pcm_frame(&slot->sound, 0);
    ma_sound_start(&slot->sound);
}

void opx_sound_play_once(OPXAudio* audio, OPXSoundHandle handle) { play_voice(audio, handle, NULL); }

void opx_sound_play_at(OPXAudio* audio, OPXSoundHandle handle, Vec3 position) { play_voice(audio, handle, &position); }

void opx_sound_stop(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    ma_sound_stop(&slot->sound);
    ma_sound_seek_to_pcm_frame(&slot->sound, 0);
}

void opx_sound_pause(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (slot) ma_sound_stop(&slot->sound);
}

void opx_sound_resume(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (slot) ma_sound_start(&slot->sound);
}

bool opx_sound_is_playing(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    return slot && ma_sound_is_playing(&slot->sound);
}

// ── Properties ────────────────────────────────────────────────────────────────

void opx_sound_set_volume(OPXAudio* audio, OPXSoundHandle handle, float volume) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    slot->fading = slot->stopAtEnd = false;   // a volume given now wins over a fade
    set_vol(audio, slot, volume);
}

void opx_sound_set_pitch(OPXAudio* audio, OPXSoundHandle handle, float pitch) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (slot) ma_sound_set_pitch(&slot->sound, pitch);
}

void opx_sound_set_looping(OPXAudio* audio, OPXSoundHandle handle, bool loop) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (slot) ma_sound_set_looping(&slot->sound, loop ? MA_TRUE : MA_FALSE);
}

void opx_sound_set_position(OPXAudio* audio, OPXSoundHandle handle, Vec3 position) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    slot->position = position;
    if (slot->placed) {   // a moving sound does this every frame
        send_position(audio, slot);
        return;
    }
    slot->placed = true;
    place(audio, slot);
}

void opx_sound_clear_position(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    slot->placed = false;
    ma_sound_set_spatialization_enabled(&slot->sound, MA_FALSE);
}

void opx_sound_set_range(OPXAudio* audio, OPXSoundHandle handle, float fullRange, float silentRange) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    slot->fullRange   = fmaxf(fullRange, 0.0f);
    slot->silentRange = silentRange > 0.0f ? fmaxf(silentRange, slot->fullRange + 0.001f) : 0.0f;
    if (slot->placed) place(audio, slot);
}

float opx_sound_volume(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    return slot ? get_vol(slot) : 0.0f;
}

// Fades are done here, a step every frame, rather than by miniaudio: its own fades stop working
// once a sound has been moved to another group
static bool group_plays(const OPXAudio* audio, int group) {
    for (uint32_t i = 0; i < audio->soundCount; i++) {
        const OPXSoundSlot* s = audio->sounds[i];
        if (s->loaded && s->group == group && ma_sound_is_playing(&s->sound) && s->volume > 0.0f) return true;
    }
    for (int i = 0; i < OPX_MAX_VOICES; i++)
        if (audio->voices[i].slot.loaded && audio->voices[i].slot.group == group && ma_sound_is_playing(&audio->voices[i].slot.sound)) return true;
    return false;
}

static void refresh_group(OPXAudio* audio, int group) {   // its volume has changed
    for (uint32_t i = 0; i < audio->soundCount; i++)
        if (audio->sounds[i]->loaded && audio->sounds[i]->group == group) set_vol(audio, audio->sounds[i], get_vol(audio->sounds[i]));
    for (int i = 0; i < OPX_MAX_VOICES; i++)
        if (audio->voices[i].slot.loaded && audio->voices[i].slot.group == group) set_vol(audio, &audio->voices[i].slot, get_vol(&audio->voices[i].slot));
}

static void update_ducks(OPXAudio* audio, float dt) {
    for (int g = 0; g < OPX_AUDIO_GROUPS; g++) {
        if (!audio->duck[g].loud) continue;
        const float to = group_plays(audio, audio->duck[g].loud - 1) ? audio->duck[g].volume : 1.0f, now = audio->duck[g].now;
        if (now == to) continue;
        audio->duck[g].now = now > to ? fmaxf(now - dt * 4.0f, to) : fminf(now + dt * 1.6f, to);   // down fast, back slowly
        refresh_group(audio, g);
    }
}

void opx_audio_update(OPXAudio* audio, float dt) {
    if (!audio || dt <= 0.0f) return;
    update_ducks(audio, dt);
    for (uint32_t i = 0; i < audio->soundCount; i++) {
        OPXSoundSlot* slot = audio->sounds[i];
        if (!slot->loaded || !slot->fading) continue;
        float v = get_vol(slot), step = slot->fadeSpeed * dt;
        v = v < slot->fadeTarget ? fminf(v + step, slot->fadeTarget) : fmaxf(v - step, slot->fadeTarget);
        set_vol(audio, slot, v);
        if (v != slot->fadeTarget) continue;
        slot->fading = false;
        if (slot->stopAtEnd) {   // faded out: stopped, and as loud as before for next time
            ma_sound_stop(&slot->sound);
            set_vol(audio, slot, slot->restore);
            slot->stopAtEnd = false;
        }
    }
}

static void start_fade(OPXAudio* audio, OPXSoundSlot* slot, float target, float seconds, bool stop) {
    float now = get_vol(slot);
    slot->fadeTarget = fmaxf(target, 0.0f);
    slot->fadeSpeed  = fabsf(slot->fadeTarget - now) / seconds;
    slot->fading     = slot->fadeSpeed > 0.0f;
    slot->stopAtEnd  = stop;
    if (!slot->fading && stop) {
        ma_sound_stop(&slot->sound);
        set_vol(audio, slot, slot->restore);
        slot->stopAtEnd = false;
    }
}

// What it is turned up to: during a fade out, what it was before
static float full_volume(const OPXSoundSlot* slot) {
    return slot->fading && slot->stopAtEnd ? slot->restore : get_vol(slot);
}

void opx_sound_fade(OPXAudio* audio, OPXSoundHandle handle, float volume, float seconds) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    if (seconds <= 0.0f) {
        slot->fading = slot->stopAtEnd = false;
        set_vol(audio, slot, fmaxf(volume, 0.0f));
        return;
    }
    start_fade(audio, slot, volume, seconds, false);
}

void opx_sound_play_faded(OPXAudio* audio, OPXSoundHandle handle, float seconds) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    float full = full_volume(slot);
    if (full <= 0.0f) full = 1.0f;
    bool playing = ma_sound_is_playing(&slot->sound) && !slot->stopAtEnd;
    if (!playing) {
        if (ma_sound_is_playing(&slot->sound)) ma_sound_stop(&slot->sound);
        if (ma_sound_at_end(&slot->sound)) ma_sound_seek_to_pcm_frame(&slot->sound, 0);
        set_vol(audio, slot, seconds > 0.0f ? 0.0f : full);
        ma_sound_start(&slot->sound);
    }
    slot->stopAtEnd = false;
    slot->fading = false;
    if (seconds > 0.0f) start_fade(audio, slot, full, seconds, false);
    else set_vol(audio, slot, full);
}

void opx_sound_stop_faded(OPXAudio* audio, OPXSoundHandle handle, float seconds) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    slot->restore = full_volume(slot);
    if (seconds <= 0.0f || !ma_sound_is_playing(&slot->sound)) {
        slot->fading = false;
        start_fade(audio, slot, 0.0f, 1.0f, true);   // at once
        ma_sound_stop(&slot->sound);
        set_vol(audio, slot, slot->restore);
        slot->fading = slot->stopAtEnd = false;
        return;
    }
    start_fade(audio, slot, 0.0f, seconds, true);
}

void opx_sound_set_group(OPXAudio* audio, OPXSoundHandle handle, OPXAudioGroup group) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    route(audio, slot, (int)group);
    for (int i = 0; i < OPX_MAX_VOICES; i++)   // copies already made follow it
        if (audio->voices[i].slot.loaded && audio->voices[i].source == handle.id) route(audio, &audio->voices[i].slot, (int)group);
}

void opx_audio_set_group_volume(OPXAudio* audio, OPXAudioGroup group, float volume) {
    if (!audio || (int)group < 0 || group >= OPX_AUDIO_GROUPS) return;
    audio->groupVolume[group] = fmaxf(volume, 0.0f);
    refresh_group(audio, (int)group);
}

float opx_audio_group_volume(const OPXAudio* audio, OPXAudioGroup group) {
    return audio && (int)group >= 0 && group < OPX_AUDIO_GROUPS ? audio->groupVolume[group] : 0.0f;
}

void opx_audio_set_master_volume(OPXAudio* audio, float volume) {
    if (audio) ma_engine_set_volume(&audio->engine, volume);
}

// ── Groups, variation and timing ──────────────────────────────────────────────

static bool is_group(OPXAudioGroup group) { return (int)group >= 0 && group < OPX_AUDIO_GROUPS; }

void opx_audio_set_filter(OPXAudio* audio, OPXAudioGroup group, float hertz) {
    if (audio && is_group(group)) atomic_store(&audio->buses[group].hertz, hertz > 0.0f ? fmaxf(hertz, 20.0f) : 0.0f);
}

void opx_audio_set_echo(OPXAudio* audio, OPXAudioGroup group, float amount, float seconds, float decay) {
    if (!audio || !is_group(group)) return;
    Bus* b = &audio->buses[group];
    if (!atomic_load(&b->ring)) {
        if (amount <= 0.0f) return;
        float* ring = calloc((size_t)(b->rate + 1) * b->channels, sizeof(float));
        if (!ring) return;
        atomic_store_explicit(&b->ring, ring, memory_order_release);
    }
    atomic_store(&b->seconds, fmaxf(0.01f, fminf(seconds, 1.0f)));
    atomic_store(&b->decay, fmaxf(0.0f, fminf(decay, 0.9f)));
    atomic_store(&b->amount, fmaxf(0.0f, fminf(amount, 1.0f)));
}

void opx_audio_duck(OPXAudio* audio, OPXAudioGroup loud, OPXAudioGroup quiet, float volume) {
    if (!audio || !is_group(loud) || !is_group(quiet) || loud == quiet) return;
    audio->duck[quiet].loud   = 1 + (int)loud;
    audio->duck[quiet].volume = fmaxf(0.0f, fminf(volume, 1.0f));
}

void opx_sound_set_variation(OPXAudio* audio, OPXSoundHandle handle, float pitch, float volume) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (!slot) return;
    slot->varyPitch  = fmaxf(0.0f, fminf(pitch, 0.9f));
    slot->varyVolume = fmaxf(0.0f, fminf(volume, 1.0f));
}

void opx_sound_set_limit(OPXAudio* audio, OPXSoundHandle handle, int most) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    if (slot) slot->most = most > 0 ? most : 0;
}

void opx_sounds_play_together(OPXAudio* audio, const OPXSoundHandle* handles, int count, float inSeconds) {
    if (!audio) return;
    // At least a moment from now, so that all of them have been told before the first begins
    const ma_uint64 when = ma_engine_get_time_in_pcm_frames(&audio->engine) + (ma_uint64)((float)ma_engine_get_sample_rate(&audio->engine) * fmaxf(inSeconds, 0.05f));
    for (int i = 0; i < count; i++) {
        OPXSoundSlot* slot = slot_of(audio, handles[i]);
        if (!slot) continue;
        ma_sound_stop(&slot->sound);
        ma_sound_seek_to_pcm_frame(&slot->sound, 0);
        ma_sound_set_start_time_in_pcm_frames(&slot->sound, when);
        ma_sound_start(&slot->sound);
    }
}

float opx_sound_seconds(OPXAudio* audio, OPXSoundHandle handle) {
    OPXSoundSlot* slot = slot_of(audio, handle);
    float seconds = 0;
    return slot && ma_sound_get_cursor_in_seconds(&slot->sound, &seconds) == MA_SUCCESS ? seconds : 0.0f;
}
