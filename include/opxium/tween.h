#ifndef OPXIUM_TWEEN_H
#define OPXIUM_TWEEN_H

#include "math.h"
#include <stdint.h>

// Things that change over time: easing curves, timers, tweens, springs and shaking. Each is a small
// struct you keep and update with dt; none needs the engine.
//
//   OPXTimer fire = opx_timer(0.25f, true);                    // every quarter of a second
//   if (opx_timer_update(&fire, dt)) shoot();
//
//   OPXTween fade = opx_tween(0, 1, 0.5f, OPX_EASE_OUT_CUBIC);  // 0 to 1 in half a second
//   alpha = opx_tween_update(&fade, dt);
//
//   OPXSpring scale = opx_spring(1, 4, 0.3f);                  // wobbles, then settles
//   scale.value = 1.4f;                                         // a kick when a coin is taken
//   size = opx_spring_update(&scale, dt);

// ── Easing ────────────────────────────────────────────────────────────────────
// Curves from 0 to 1 that start or end gently. IN starts slowly, OUT ends slowly, IN_OUT both.
// BACK goes a little past the end and comes back, ELASTIC wobbles and BOUNCE bounces.

typedef enum {
    OPX_EASE_LINEAR,
    OPX_EASE_IN_QUAD,    OPX_EASE_OUT_QUAD,    OPX_EASE_IN_OUT_QUAD,
    OPX_EASE_IN_CUBIC,   OPX_EASE_OUT_CUBIC,   OPX_EASE_IN_OUT_CUBIC,
    OPX_EASE_IN_QUART,   OPX_EASE_OUT_QUART,   OPX_EASE_IN_OUT_QUART,
    OPX_EASE_IN_SINE,    OPX_EASE_OUT_SINE,    OPX_EASE_IN_OUT_SINE,
    OPX_EASE_IN_EXPO,    OPX_EASE_OUT_EXPO,    OPX_EASE_IN_OUT_EXPO,
    OPX_EASE_IN_BACK,    OPX_EASE_OUT_BACK,    OPX_EASE_IN_OUT_BACK,
    OPX_EASE_IN_ELASTIC, OPX_EASE_OUT_ELASTIC, OPX_EASE_IN_OUT_ELASTIC,
    OPX_EASE_IN_BOUNCE,  OPX_EASE_OUT_BOUNCE,  OPX_EASE_IN_OUT_BOUNCE,
    OPX_EASE_COUNT
} OPXEase;

// t from 0 to 1 (clamped) through the curve. 0 gives 0 and 1 gives 1 for every curve.
float opx_ease(OPXEase ease, float t);

// ── Timer ─────────────────────────────────────────────────────────────────────

typedef struct {
    float duration;   // seconds
    float time;       // seconds since it started, or since the last lap
    bool  repeat;     // starts again by itself
    bool  running;
    bool  done;       // a timer that does not repeat has run out
} OPXTimer;

// Starts running at once
OPXTimer opx_timer(float seconds, bool repeat);
// True on the update in which it runs out (every lap, if it repeats)
bool  opx_timer_update(OPXTimer* timer, float dt);
void  opx_timer_restart(OPXTimer* timer);
void  opx_timer_stop(OPXTimer* timer);
float opx_timer_progress(const OPXTimer* timer);   // 0 to 1
float opx_timer_left(const OPXTimer* timer);       // seconds

// ── Tween ─────────────────────────────────────────────────────────────────────

typedef enum {
    OPX_TWEEN_ONCE,        // stops at the end
    OPX_TWEEN_LOOP,        // jumps back to the start
    OPX_TWEEN_PING_PONG,   // goes back and forth
} OPXTweenMode;

typedef struct {
    float        from, to;
    float        duration;   // seconds for one way
    float        delay;      // seconds to wait before starting
    OPXEase      ease;
    OPXTweenMode mode;
    float        time;
    float        value;      // where it is now
    bool         done;       // a ONCE tween has reached `to`
} OPXTween;

OPXTween opx_tween(float from, float to, float seconds, OPXEase ease);
// Moves it on and returns its value
float opx_tween_update(OPXTween* tween, float dt);
// How far along it is, through the curve: 0 to 1 (BACK and ELASTIC go a little outside). Use it to
// move anything: vec2_lerp(start, end, opx_tween_progress(&t)).
float opx_tween_progress(const OPXTween* tween);
void  opx_tween_restart(OPXTween* tween);

// ── Spring ────────────────────────────────────────────────────────────────────
// A value pulled towards `target` as if by a spring: it overshoots and settles. Lovely for things
// that should feel alive: a coin that pops when taken, a menu that slides in, a camera that lags.

typedef struct {
    float value, velocity, target;
    float frequency;   // wobbles a second (try 3)
    float damping;     // 0 wobbles for ever, 1 settles without overshooting (try 0.4)
} OPXSpring;

typedef struct {
    Vec2  value, velocity, target;
    float frequency, damping;
} OPXSpring2;

// Starts at rest on `value`, which is also the target
OPXSpring  opx_spring(float value, float frequency, float damping);
float      opx_spring_update(OPXSpring* spring, float dt);
OPXSpring2 opx_spring2(Vec2 value, float frequency, float damping);
Vec2       opx_spring2_update(OPXSpring2* spring, float dt);

// ── Shake ─────────────────────────────────────────────────────────────────────
// For a camera that shakes when something big happens. Add to it, and each frame it gives an offset
// that is smooth, random and dies away. The engine has one for its camera: opx_camera_shake.

typedef struct {
    float    trauma;      // 0 to 1: how much shaking is left
    float    decay;       // trauma lost a second (default 1.5)
    float    strength;    // offset in pixels at full trauma (default 12)
    float    frequency;   // how fast it moves (default 25)
    float    time;
    uint32_t seed;
} OPXShake;

OPXShake opx_shake_make(float strength);
// 0.3 for a hit, 1 for an explosion; it adds up to at most 1
void     opx_shake_add(OPXShake* shake, float amount);
// The offset for this frame
Vec2     opx_shake_update(OPXShake* shake, float dt);

#endif // OPXIUM_TWEEN_H
