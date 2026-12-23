#include "opxium/tween.h"
#include "../world/noise.h"

// ── Easing ────────────────────────────────────────────────────────────────────

static float bounce_out(float t) {
    const float n = 7.5625f, d = 2.75f;
    if (t < 1.0f / d) return n * t * t;
    if (t < 2.0f / d) { t -= 1.5f / d;   return n * t * t + 0.75f; }
    if (t < 2.5f / d) { t -= 2.25f / d;  return n * t * t + 0.9375f; }
    t -= 2.625f / d;
    return n * t * t + 0.984375f;
}

float opx_ease(OPXEase ease, float t) {
    t = opx_clamp01(t);
    if (t == 0.0f || t == 1.0f) return t;
    const float back = 1.70158f, back2 = back * 1.525f;
    const float elastic = OPX_TAU / 3.0f, elastic2 = OPX_TAU / 4.5f;
    float u = 1.0f - t;
    switch (ease) {
    case OPX_EASE_LINEAR:         return t;
    case OPX_EASE_IN_QUAD:        return t * t;
    case OPX_EASE_OUT_QUAD:       return 1.0f - u * u;
    case OPX_EASE_IN_OUT_QUAD:    return t < 0.5f ? 2.0f * t * t : 1.0f - 2.0f * u * u;
    case OPX_EASE_IN_CUBIC:       return t * t * t;
    case OPX_EASE_OUT_CUBIC:      return 1.0f - u * u * u;
    case OPX_EASE_IN_OUT_CUBIC:   return t < 0.5f ? 4.0f * t * t * t : 1.0f - 4.0f * u * u * u;
    case OPX_EASE_IN_QUART:       return t * t * t * t;
    case OPX_EASE_OUT_QUART:      return 1.0f - u * u * u * u;
    case OPX_EASE_IN_OUT_QUART:   return t < 0.5f ? 8.0f * t * t * t * t : 1.0f - 8.0f * u * u * u * u;
    case OPX_EASE_IN_SINE:        return 1.0f - cosf(t * OPX_PI * 0.5f);
    case OPX_EASE_OUT_SINE:       return sinf(t * OPX_PI * 0.5f);
    case OPX_EASE_IN_OUT_SINE:    return 0.5f - 0.5f * cosf(t * OPX_PI);
    case OPX_EASE_IN_EXPO:        return powf(2.0f, 10.0f * t - 10.0f);
    case OPX_EASE_OUT_EXPO:       return 1.0f - powf(2.0f, -10.0f * t);
    case OPX_EASE_IN_OUT_EXPO:    return t < 0.5f ? powf(2.0f, 20.0f * t - 10.0f) * 0.5f : (2.0f - powf(2.0f, -20.0f * t + 10.0f)) * 0.5f;
    case OPX_EASE_IN_BACK:        return (back + 1.0f) * t * t * t - back * t * t;
    case OPX_EASE_OUT_BACK:       return 1.0f + (back + 1.0f) * powf(t - 1.0f, 3.0f) + back * powf(t - 1.0f, 2.0f);
    case OPX_EASE_IN_OUT_BACK:
        return t < 0.5f ? (powf(2.0f * t, 2.0f) * ((back2 + 1.0f) * 2.0f * t - back2)) * 0.5f
                        : (powf(2.0f * t - 2.0f, 2.0f) * ((back2 + 1.0f) * (t * 2.0f - 2.0f) + back2) + 2.0f) * 0.5f;
    case OPX_EASE_IN_ELASTIC:     return -powf(2.0f, 10.0f * t - 10.0f) * sinf((t * 10.0f - 10.75f) * elastic);
    case OPX_EASE_OUT_ELASTIC:    return powf(2.0f, -10.0f * t) * sinf((t * 10.0f - 0.75f) * elastic) + 1.0f;
    case OPX_EASE_IN_OUT_ELASTIC:
        return t < 0.5f ? -(powf(2.0f, 20.0f * t - 10.0f) * sinf((20.0f * t - 11.125f) * elastic2)) * 0.5f
                        : (powf(2.0f, -20.0f * t + 10.0f) * sinf((20.0f * t - 11.125f) * elastic2)) * 0.5f + 1.0f;
    case OPX_EASE_IN_BOUNCE:      return 1.0f - bounce_out(u);
    case OPX_EASE_OUT_BOUNCE:     return bounce_out(t);
    case OPX_EASE_IN_OUT_BOUNCE:
        return t < 0.5f ? (1.0f - bounce_out(1.0f - 2.0f * t)) * 0.5f : (1.0f + bounce_out(2.0f * t - 1.0f)) * 0.5f;
    default: return t;
    }
}

// ── Timer ─────────────────────────────────────────────────────────────────────

OPXTimer opx_timer(float seconds, bool repeat) {
    return (OPXTimer){.duration = seconds, .repeat = repeat, .running = true};
}

bool opx_timer_update(OPXTimer* timer, float dt) {
    if (!timer->running) return false;
    timer->time += dt;
    if (timer->time < timer->duration) return false;
    if (timer->repeat && timer->duration > 0.0f) {
        timer->time = fmodf(timer->time, timer->duration);
    } else {
        timer->time = timer->duration;
        timer->running = false;
        timer->done = true;
    }
    return true;
}

void opx_timer_restart(OPXTimer* timer) {
    timer->time = 0.0f;
    timer->running = true;
    timer->done = false;
}

void opx_timer_stop(OPXTimer* timer) { timer->running = false; }

float opx_timer_progress(const OPXTimer* timer) {
    return timer->duration > 0.0f ? opx_clamp01(timer->time / timer->duration) : 1.0f;
}

float opx_timer_left(const OPXTimer* timer) { return fmaxf(timer->duration - timer->time, 0.0f); }

// ── Tween ─────────────────────────────────────────────────────────────────────

OPXTween opx_tween(float from, float to, float seconds, OPXEase ease) {
    return (OPXTween){.from = from, .to = to, .duration = seconds, .ease = ease, .value = from};
}

// 0 to 1 along one way, before the curve
static float raw_progress(const OPXTween* tween) {
    float t = tween->time - tween->delay;
    if (t <= 0.0f) return 0.0f;
    if (tween->duration <= 0.0f) return 1.0f;
    float laps = t / tween->duration;
    switch (tween->mode) {
    case OPX_TWEEN_LOOP:      return laps - floorf(laps);
    case OPX_TWEEN_PING_PONG: return opx_ping_pong(laps, 1.0f);
    default:                  return fminf(laps, 1.0f);
    }
}

float opx_tween_progress(const OPXTween* tween) { return opx_ease(tween->ease, raw_progress(tween)); }

float opx_tween_update(OPXTween* tween, float dt) {
    tween->time += dt;
    if (tween->mode == OPX_TWEEN_ONCE && tween->time - tween->delay >= tween->duration) tween->done = true;
    tween->value = opx_lerp(tween->from, tween->to, opx_tween_progress(tween));
    return tween->value;
}

void opx_tween_restart(OPXTween* tween) {
    tween->time = 0.0f;
    tween->done = false;
    tween->value = tween->from;
}

// ── Spring ────────────────────────────────────────────────────────────────────

#define SPRING_STEP (1.0f / 240.0f)   // small steps keep stiff springs from blowing up

static void spring_step(float* value, float* velocity, float target, float frequency, float damping, float dt) {
    float w = OPX_TAU * fmaxf(frequency, 0.0f);
    float k = w * w, c = 2.0f * fmaxf(damping, 0.0f) * w;
    *velocity += (-(*value - target) * k - *velocity * c) * dt;   // velocity first: stays stable
    *value += *velocity * dt;
}

static int spring_steps(float dt, float* step) {
    if (dt <= 0.0f) return 0;
    int n = (int)ceilf(dt / SPRING_STEP);
    if (n > 240) n = 240;
    *step = dt / (float)n;
    return n;
}

OPXSpring opx_spring(float value, float frequency, float damping) {
    return (OPXSpring){.value = value, .target = value, .frequency = frequency, .damping = damping};
}

float opx_spring_update(OPXSpring* s, float dt) {
    float h = 0.0f;
    for (int i = spring_steps(dt, &h); i > 0; i--) spring_step(&s->value, &s->velocity, s->target, s->frequency, s->damping, h);
    return s->value;
}

OPXSpring2 opx_spring2(Vec2 value, float frequency, float damping) {
    return (OPXSpring2){.value = value, .target = value, .frequency = frequency, .damping = damping};
}

Vec2 opx_spring2_update(OPXSpring2* s, float dt) {
    float h = 0.0f;
    for (int i = spring_steps(dt, &h); i > 0; i--) {
        spring_step(&s->value.x, &s->velocity.x, s->target.x, s->frequency, s->damping, h);
        spring_step(&s->value.y, &s->velocity.y, s->target.y, s->frequency, s->damping, h);
    }
    return s->value;
}

// ── Shake ─────────────────────────────────────────────────────────────────────

OPXShake opx_shake_make(float strength) {
    return (OPXShake){.decay = 1.5f, .strength = strength > 0.0f ? strength : 12.0f, .frequency = 25.0f, .seed = 77u};
}

void opx_shake_add(OPXShake* shake, float amount) { shake->trauma = opx_clamp01(shake->trauma + amount); }

Vec2 opx_shake_update(OPXShake* shake, float dt) {
    if (shake->trauma <= 0.0f) return vec2_zero();
    shake->time += dt;
    float power = shake->trauma * shake->trauma * shake->strength;   // squared: small knocks stay small
    float t = shake->time * shake->frequency;
    Vec2 offset = vec2((opx_noise_value(t, 0.5f, shake->seed) * 2.0f - 1.0f) * power,
                       (opx_noise_value(t, 7.5f, shake->seed + 1u) * 2.0f - 1.0f) * power);
    shake->trauma = fmaxf(shake->trauma - shake->decay * dt, 0.0f);
    return offset;
}
