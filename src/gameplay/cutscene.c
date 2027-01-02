#include "opxium/cutscene.h"
#include "opxium/engine.h"
#include "opxium/shortcuts.h"
#include "opxium/story.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum { MOVE, CAMERA, CLIP, SAY, WAIT, SOUND, FADE, EMIT, DO } Kind;

typedef struct OPXCutStep_ {
    Kind  kind;
    bool  withNext;       // the next one goes on at the same time
    bool  begun, done;
    float time, seconds;
    Vec3* what;
    Vec3  from, to;
    float zoomFrom, zoom;
    OPXArtPlayer* player;
    OPXArt*       art;
    bool  wait, dark;
    OPXSoundHandle sound;
    OPXCutFn fn;
    void* data;
    char  name[64];       // of a clip, an event or who speaks
    char  text[OPX_CUT_TEXT];
} Step;

// ── Adding steps ──────────────────────────────────────────────────────────────

static Step* add(OPXCutscene* c, Kind kind, float seconds) {
    static Step nowhere;   // out of memory: the step is lost, and nothing breaks
    if (c->count == c->capacity) {
        const int bigger = c->capacity ? c->capacity * 2 : 16;
        Step* grown = realloc(c->steps, sizeof(Step) * (size_t)bigger);
        if (!grown) return &nowhere;
        c->steps = grown;
        c->capacity = bigger;
        c->text = c->speaker = NULL;   // they pointed into the old place; the next update sets them
    }
    if (c->together && c->count > 0) c->steps[c->count - 1].withNext = true;
    c->together = false;
    Step* s = &c->steps[c->count++];
    memset(s, 0, sizeof(*s));
    s->kind    = kind;
    s->seconds = fmaxf(seconds, 0);
    return s;
}

void opx_cut_with(OPXCutscene* c) { c->together = true; }

void opx_cut_move(OPXCutscene* c, Vec3* what, Vec3 to, float seconds) {
    Step* s = add(c, MOVE, seconds);
    s->what = what;
    s->to   = to;
}

void opx_cut_camera(OPXCutscene* c, Vec2 to, float zoom, float seconds) {
    Step* s = add(c, CAMERA, seconds);
    s->to   = vec3(to.x, to.y, 0);
    s->zoom = zoom;
}

void opx_cut_clip(OPXCutscene* c, OPXArtPlayer* player, OPXArt* art, const char* clip, bool wait) {
    Step* s = add(c, CLIP, 0);
    s->player = player;
    s->art    = art;
    s->wait   = wait;
    snprintf(s->name, sizeof(s->name), "%s", clip ? clip : "");
}

void opx_cut_say(OPXCutscene* c, const char* speaker, const char* text, float seconds) {
    Step* s = add(c, SAY, seconds);
    snprintf(s->name, sizeof(s->name), "%s", speaker ? speaker : "");
    snprintf(s->text, sizeof(s->text), "%s", text ? text : "");
}

void opx_cut_wait(OPXCutscene* c, float seconds) { add(c, WAIT, seconds); }
void opx_cut_sound(OPXCutscene* c, OPXSoundHandle sound) { add(c, SOUND, 0)->sound = sound; }
void opx_cut_fade(OPXCutscene* c, bool dark, float seconds) { add(c, FADE, seconds)->dark = dark; }

void opx_cut_event(OPXCutscene* c, const char* name) {
    Step* s = add(c, EMIT, 0);
    snprintf(s->name, sizeof(s->name), "%s", name);
}

void opx_cut_do(OPXCutscene* c, OPXCutFn fn, void* data) {
    Step* s = add(c, DO, 0);
    s->fn   = fn;
    s->data = data;
}

// ── Running ───────────────────────────────────────────────────────────────────

// True when it is over. It works on a copy, since what a step calls may add steps and move them all.
static bool run(OPXCutscene* c, OpxiumEngine* e, Step* s, float dt, bool skip) {
    const bool first = !s->begun;
    s->begun = true;
    s->time += dt;
    const float t = skip || s->seconds <= 0 ? 1.0f : opx_clamp01(s->time / s->seconds);
    switch (s->kind) {
    case MOVE:
        if (first && s->what) s->from = *s->what;
        if (s->what) *s->what = t >= 1 ? s->to : vec3_lerp(s->from, s->to, t);
        return t >= 1;
    case CAMERA: {
        if (!e) return true;
        if (first) {
            s->from     = vec3(e->camera.position.x, e->camera.position.y, 0);
            s->zoomFrom = e->camera.zoom;
        }
        const float k = t * t * (3 - 2 * t);   // starts and ends gently
        e->camera.position = vec2(s->from.x + (s->to.x - s->from.x) * k, s->from.y + (s->to.y - s->from.y) * k);
        if (s->zoom > 0) e->camera.zoom = s->zoomFrom + (s->zoom - s->zoomFrom) * k;
        return t >= 1;
    }
    case CLIP:
        if (!s->player) return true;
        if (first) {
            if (s->wait) opx_art_play_once(s->player, s->art, s->name[0] ? s->name : NULL);
            else opx_art_play(s->player, s->art, s->name[0] ? s->name : NULL);
            if (!s->wait) return true;
            if (!skip) return false;   // `finished` may still be that of the clip before
        }
        // Skipped: the last frame, as if it had played
        for (int i = 0; skip && !s->player->finished && i < 10000; i++) opx_art_update(s->player, 0.1f);
        return s->player->finished || strcmp(s->player->clip, s->name) != 0;   // or another clip took its place
    case SAY:
        if (skip || (s->seconds > 0 && t >= 1)) return true;
        if (c->goOn && !first) { c->goOn = false; return true; }
        return false;
    case WAIT: return t >= 1;
    case SOUND:
        if (!skip && e) opx_sound_play_once(e->audio, s->sound);
        return true;
    case FADE:
        if (!e) return true;
        if (first || skip) {
            if (s->dark) opx_fade_out(e, skip ? 0 : s->seconds, 0x000000);
            else opx_fade_in(e, skip ? 0 : s->seconds);
        }
        return t >= 1;
    case EMIT:
        if (e) opx_emit(&e->events, s->name, NULL);
        return true;
    case DO: {
        // `time` is what had passed before this frame, so the first call gets 0
        const bool over = !s->fn || s->fn(e, skip ? s->time : s->time - dt, skip, s->data);
        return over || skip;
    }
    }
    return true;
}

static void advance(OPXCutscene* c, OpxiumEngine* e, float dt, bool skip) {
    // A step that takes no time lets the next begin in the same frame
    for (int guard = 0; c->count > 0 && guard < 10000; guard++) {
        bool over = true;
        int last = 0;
        for (int i = 0; i < c->count; i++) {
            Step s = c->steps[i];
            if (!s.done) {
                s.done = run(c, e, &s, dt, skip);
                if (i >= c->count) return;   // it cleared the scene
                s.withNext = c->steps[i].withNext;
                c->steps[i] = s;
            }
            if (!s.done) over = false;
            last = i;
            if (!s.withNext) break;
        }
        if (!over) break;
        c->count -= last + 1;
        memmove(c->steps, c->steps + last + 1, sizeof(Step) * (size_t)c->count);
        dt = 0;
    }
    c->speaker = c->text = NULL;
    for (int i = 0; i < c->count; i++) {
        const Step* s = &c->steps[i];
        if (s->kind == SAY && s->begun && !s->done) { c->speaker = s->name; c->text = s->text; }
        if (!s->withNext) break;
    }
    c->goOn = false;
}

void opx_cut_update(OPXCutscene* c, OpxiumEngine* engine, float dt) { advance(c, engine, dt, false); }
void opx_cut_skip(OPXCutscene* c, OpxiumEngine* engine) { advance(c, engine, 0, true); }
bool opx_cut_running(const OPXCutscene* c) { return c->count > 0; }
void opx_cut_continue(OPXCutscene* c) { c->goOn = c->text != NULL; }

void opx_cut_clear(OPXCutscene* c) {
    free(c->steps);
    c->steps = NULL;
    c->count = c->capacity = 0;
    c->speaker = c->text = NULL;
    c->together = c->goOn = false;
}

// ── Text ──────────────────────────────────────────────────────────────────────

void opx_cut_actor(OPXCutscene* c, const char* name, Vec3* at, OPXArtPlayer* player, OPXArt* art) {
    int i = 0;
    while (i < c->actorCount && strcmp(c->actors[i].name, name) != 0) i++;
    if (i == (int)(sizeof(c->actors) / sizeof(c->actors[0]))) {
        fprintf(stderr, "[Opxium Cutscene] No room for %s: there are %d actors\n", name, i);
        return;
    }
    if (i == c->actorCount) c->actorCount++;
    snprintf(c->actors[i].name, sizeof(c->actors[i].name), "%s", name);
    c->actors[i].at     = at;
    c->actors[i].player = player;
    c->actors[i].art    = art;
}

static int actor(const OPXCutscene* c, const char* name) {
    for (int i = 0; i < c->actorCount; i++) if (strcmp(c->actors[i].name, name) == 0) return i;
    return -1;
}

static bool number(const char* text, float* out) {
    char* end;
    const double v = strtod(text, &end);
    *out = (float)v;
    return end != text && *end == '\0' && isfinite(v);
}

bool opx_cut_line(OPXCutscene* c, OpxiumEngine* engine, const char* line) {
    while (*line == ' ' || *line == '\t' || *line == '!') line++;
    char words[6][64] = {{0}};
    int n = 0, used = 0, got = 0;
    for (const char* p = line; n < 6 && sscanf(p, "%63s%n", words[n], &used) == 1; p += used) n++;
    if (n > 1 && strcmp(words[0], "and") == 0) {
        const bool before = c->together;
        c->together = true;
        if (opx_cut_line(c, engine, strstr(line, "and") + 3)) return true;
        c->together = before;
        return false;
    }
    float v[5] = {0};
    for (int i = 1; i < n; i++) {   // the numbers after the names
        if (number(words[i], &v[got])) got++;
        else if (got > 0) break;
    }
    const char* what = words[0];
    const int who = n > 1 ? actor(c, words[1]) : -1;
    if (strcmp(what, "walk") == 0 && who >= 0 && c->actors[who].at && got == 3) {
        opx_cut_move(c, c->actors[who].at, vec3(v[0], v[1], c->actors[who].at->z), v[2]);
    } else if (strcmp(what, "camera") == 0 && who >= 0 && c->actors[who].at && got >= 1) {
        const Vec3 at = *c->actors[who].at;
        opx_cut_camera(c, vec2(at.x, at.y), got > 1 ? v[1] : 0, v[0]);
    } else if (strcmp(what, "camera") == 0 && got >= 3) {
        opx_cut_camera(c, vec2(v[0], v[1]), got > 3 ? v[3] : 0, v[2]);
    } else if (strcmp(what, "clip") == 0 && who >= 0 && c->actors[who].player && n >= 3) {
        opx_cut_clip(c, c->actors[who].player, c->actors[who].art, words[2], n > 3 && strcmp(words[3], "wait") == 0);
    } else if (strcmp(what, "say") == 0 && strchr(line, ':')) {
        const char* from = line + 3;
        const char* colon = strchr(line, ':');
        while (*from == ' ') from++;
        const char* text = colon + 1;
        while (*text == ' ') text++;
        char speaker[64];
        snprintf(speaker, sizeof(speaker), "%.*s", (int)(colon - from), from);
        opx_cut_say(c, speaker, text, 0);
    } else if (strcmp(what, "wait") == 0 && got == 1) {
        opx_cut_wait(c, v[0]);
    } else if (strcmp(what, "fade") == 0 && got == 1 && (strcmp(words[1], "out") == 0 || strcmp(words[1], "in") == 0)) {
        opx_cut_fade(c, words[1][0] == 'o', v[0]);
    } else if (strcmp(what, "sound") == 0 && n == 2 && engine) {
        opx_cut_sound(c, opx_assets_sound(engine, words[1]));
    } else if (strcmp(what, "emit") == 0 && n == 2) {
        opx_cut_event(c, words[1]);
    } else {
        fprintf(stderr, "[Opxium Cutscene] Cannot read \"%s\" (see cutscene.h for what a line may say, and give its actors with opx_cut_actor)\n", line);
        return false;
    }
    return true;
}

static void from_story(const char* command, void* data) {
    struct { OPXCutscene* cut; OpxiumEngine* engine; } const* to = data;
    opx_cut_line(to->cut, to->engine, command);
}

void opx_cut_from_story(OPXCutscene* c, OpxiumEngine* engine, OPXStory* story) {
    const struct { OPXCutscene* cut; OpxiumEngine* engine; } to = {c, engine};
    opx_story_use_commands(story, from_story, &to, sizeof(to));
}
