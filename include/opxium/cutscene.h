#ifndef OPXIUM_CUTSCENE_H
#define OPXIUM_CUTSCENE_H

#include "math.h"
#include "art.h"
#include "audio.h"

// Steps that happen one after another, or at once: walk here, look there, play a clip, say this. Also
// the queue of a turn-based game that waits for its animations. Skipping leaves everything where it
// would have ended.
//
//   opx_cut_camera(&cut, vec2(400, 200), 2, 1.5f);            // where, zoom (0: as it is), seconds
//   opx_cut_move(&cut, &elder.at, vec3(380, 210, 0), 2);
//   opx_cut_with(&cut);                                       // the next goes on at the same time
//   opx_cut_clip(&cut, &elder.anim, elderArt, "walk", false);
//   opx_cut_say(&cut, "Elder", "You are late.", 0);           // 0: until opx_cut_continue
//
//   every frame:  opx_cut_update(&cut, engine, dt);
//   in ui:        if (cut.text) opx_ui_text("%s: %s", cut.speaker, cut.text);
//   if (opx_action_pressed(in, "jump")) opx_cut_continue(&cut);
//   if (opx_action_pressed(in, "pause")) opx_cut_skip(&cut, engine);

#define OPX_CUT_TEXT 256

struct OPXCutscene;
struct OpxiumEngine;

// A step of your own. Called every frame with the seconds since it began; true when it is over. When
// `skipping`, leave things as they are at the end and return true.
typedef bool (*OPXCutFn)(struct OpxiumEngine* engine, float time, bool skipping, void* data);

typedef struct OPXCutscene {
    struct OPXCutStep_* steps;
    int         count, capacity;
    bool        together;      // opx_cut_with was called
    bool        goOn;          // opx_cut_continue was called
    const char* speaker;       // what is being said now; text is NULL when nothing is
    const char* text;
    struct { char name[32]; Vec3* at; OPXArtPlayer* player; OPXArt* art; } actors[16];
    int         actorCount;
} OPXCutscene;

// A scene of zeroes ({0}) is ready to use. Steps can be added while it runs.
void opx_cut_move(OPXCutscene* cut, Vec3* what, Vec3 to, float seconds);   // in a straight line
void opx_cut_camera(OPXCutscene* cut, Vec2 to, float zoom, float seconds); // stop opx_camera_track meanwhile
// Plays a clip. With `wait` the step is over when the clip is; otherwise at once.
void opx_cut_clip(OPXCutscene* cut, OPXArtPlayer* player, OPXArt* art, const char* clip, bool wait);
void opx_cut_say(OPXCutscene* cut, const char* speaker, const char* text, float seconds);   // the words are copied
void opx_cut_wait(OPXCutscene* cut, float seconds);
void opx_cut_sound(OPXCutscene* cut, OPXSoundHandle sound);                // not when skipped
void opx_cut_fade(OPXCutscene* cut, bool dark, float seconds);
void opx_cut_event(OPXCutscene* cut, const char* name);                    // opx_emit on engine->events
void opx_cut_do(OPXCutscene* cut, OPXCutFn fn, void* data);
// The step just added and the next one go on at the same time. What follows waits for both.
void opx_cut_with(OPXCutscene* cut);

void opx_cut_update(OPXCutscene* cut, struct OpxiumEngine* engine, float dt);
bool opx_cut_running(const OPXCutscene* cut);
void opx_cut_continue(OPXCutscene* cut);     // the player has read it
void opx_cut_skip(OPXCutscene* cut, struct OpxiumEngine* engine);   // to the end of all there is
void opx_cut_clear(OPXCutscene* cut);        // forgets the steps, where they are; also frees them

// ── Written as text ───────────────────────────────────────────────────────────
// Give names to what can be moved, and a line of text becomes a step:
//
//   walk elder 380 210 2       to a place, in seconds        clip elder wave      (with "wait" at the end)
//   camera elder 1.5 2         to someone, or to a place     say Elder: You are late.
//   camera 400 200 1.5         (the last number is a zoom, and can be left out)
//   wait 0.5   fade out 1   fade in 1   sound bell.ogg   emit gate_opens
//   and walk ...               at the same time as the line before
//
// In a story file (story.h) lines that begin with ! are such steps:  ! walk elder 380 210 2
void opx_cut_actor(OPXCutscene* cut, const char* name, Vec3* at, OPXArtPlayer* player, OPXArt* art);   // NULL for what it has not
// False, and says why, if it cannot be read
bool opx_cut_line(OPXCutscene* cut, struct OpxiumEngine* engine, const char* line);

struct OPXStory;
// The ! lines of this story become steps of this scene. The scene must stay where it is.
void opx_cut_from_story(OPXCutscene* cut, struct OpxiumEngine* engine, struct OPXStory* story);

#endif // OPXIUM_CUTSCENE_H
