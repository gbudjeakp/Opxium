#include "opxium/replay.h"
#include "opxium/engine.h"
#include "opxium/random.h"
#include "../../vendor/stb_image.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// "OPXR", 1, how big a frame is, the seed; then for each frame its time, how many bytes changed since
// the frame before, and those: where (2) and what (1).

struct OPXReplay {
    FILE*       file;
    bool        record;
    uint32_t    seed;
    OPXRawInput last;
};

typedef struct { char mark[4]; uint32_t version, size, seed; } Head;

OPXReplay* opx_replay_open(const char* path, bool record) {
    OPXReplay* r = calloc(1, sizeof(OPXReplay));
    if (!r) return NULL;
    r->record = record;
    r->file   = fopen(path, record ? "wb" : "rb");
    Head h = {{'O', 'P', 'X', 'R'}, 1, sizeof(OPXRawInput), opx_random_u32(opx_rand_shared())};
    Head got;
    bool ok = r->file != NULL;
    if (ok && record) ok = fwrite(&h, sizeof(h), 1, r->file) == 1;
    else if (ok) {
        ok = fread(&got, sizeof(got), 1, r->file) == 1 && memcmp(got.mark, h.mark, 4) == 0 && got.version == 1 && got.size == h.size;
        if (!ok) fprintf(stderr, "[Opxium Replay] %s is not a recording of this version\n", path);
        else h.seed = got.seed;
    } else fprintf(stderr, "[Opxium Replay] Cannot open %s\n", path);
    if (!ok) { opx_replay_close(r); return NULL; }
    r->seed = h.seed;
    opx_rand_seed(h.seed);
    return r;
}

bool opx_replay_frame(OPXReplay* r, OPXRawInput* raw, float* dt) {
    unsigned char* last = (unsigned char*)&r->last;
    uint16_t count = 0;
    if (r->record) {
        const unsigned char* now = (const unsigned char*)raw;
        for (size_t i = 0; i < sizeof(*raw); i++) count += now[i] != last[i];
        fwrite(dt, sizeof(*dt), 1, r->file);
        fwrite(&count, sizeof(count), 1, r->file);
        for (size_t i = 0; i < sizeof(*raw); i++) {
            if (now[i] == last[i]) continue;
            const uint16_t at = (uint16_t)i;
            fwrite(&at, sizeof(at), 1, r->file);
            fwrite(&now[i], 1, 1, r->file);
        }
        memcpy(last, now, sizeof(*raw));
        return !ferror(r->file);
    }
    float time;
    if (fread(&time, sizeof(time), 1, r->file) != 1 || fread(&count, sizeof(count), 1, r->file) != 1) return false;
    for (int i = 0; i < count; i++) {
        uint16_t at;
        unsigned char value;
        if (fread(&at, sizeof(at), 1, r->file) != 1 || fread(&value, 1, 1, r->file) != 1 || at >= sizeof(r->last)) return false;
        last[at] = value;
    }
    *raw = r->last;
    if (raw->typedCount < 0 || raw->typedCount > OPX_TYPED_MAX) raw->typedCount = 0;
    *dt = isfinite(time) ? time : 0;
    return true;
}

void opx_replay_close(OPXReplay* r) {
    if (!r) return;
    if (r->file) fclose(r->file);
    free(r);
}

static bool begin(OpxiumEngine* engine, const char* path, bool record) {
    opx_replay_stop(engine);
    engine->replay = opx_replay_open(path, record);
    if (engine->replay) printf("[Opxium Replay] %s %s\n", record ? "Recording to" : "Playing", path);
    return engine->replay != NULL;
}

bool opx_replay_record(OpxiumEngine* engine, const char* path) { return begin(engine, path, true); }
bool opx_replay_play(OpxiumEngine* engine, const char* path) { return begin(engine, path, false); }

void opx_replay_stop(OpxiumEngine* engine) {
    opx_replay_close(engine->replay);
    engine->replay = NULL;
}

bool opx_replay_playing(const OpxiumEngine* engine) { return engine->replay && !engine->replay->record; }

float opx_picture_difference(const char* a, const char* b) {
    int w[2], h[2], n;
    unsigned char* p = stbi_load(a, &w[0], &h[0], &n, 4);
    unsigned char* q = stbi_load(b, &w[1], &h[1], &n, 4);
    float out = -1;
    if (p && q && w[0] == w[1] && h[0] == h[1]) {
        double sum = 0;
        const size_t bytes = (size_t)w[0] * (size_t)h[0] * 4;
        for (size_t i = 0; i < bytes; i++) sum += abs(p[i] - q[i]);
        out = (float)(sum / ((double)bytes * 255.0));
    }
    stbi_image_free(p);
    stbi_image_free(q);
    return out;
}
