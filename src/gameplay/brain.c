#include "opxium/brain.h"
#include "opxium/raycast.h"
#include <math.h>
#include <string.h>

#define NOISE_SECONDS 0.5f

// ── Senses ────────────────────────────────────────────────────────────────────

bool opx_sense_sees(const OPXSenses* s, const OPXTilemap* map, Vec2 from, Vec2 facing, Vec2 target) {
    const float distance = vec2_dist(from, target);
    if (distance > s->range && distance > s->close) return false;
    if (distance > s->close && s->angle > 0.0f && vec2_len_sq(facing) > 0.0f &&
        fabsf(vec2_angle_between(facing, vec2_sub(target, from))) > s->angle * 0.5f) return false;
    return !map || !s->walls || !opx_tilemap_raycast(map, from, target, s->walls, NULL);
}

void opx_sense_noise(OPXWorldSenses* w, Vec2 at, float loudness, int kind) {
    w->noises[w->made % OPX_NOISES] = (OPXNoise){at, loudness, kind, 0.0f, w->made + 1};
    w->made++;
}

void opx_sense_update(OPXWorldSenses* w, float dt) {
    for (int i = 0; i < OPX_NOISES; i++) {
        OPXNoise* n = &w->noises[i];
        if (n->id && (n->age += dt) > NOISE_SECONDS) n->id = 0;
    }
}

bool opx_sense_hears(const OPXWorldSenses* w, Vec2 from, float hearing, int after, OPXNoise* heard) {
    float best = 0.0f;
    for (int i = 0; i < OPX_NOISES; i++) {
        const OPXNoise* n = &w->noises[i];
        const float reach = n->loudness * hearing;
        if (n->id == 0 || n->id <= after || !(reach > 0.0f)) continue;
        const float clear = 1.0f - vec2_dist(from, n->at) / reach;   // 1 beside it, 0 as far as it goes
        if (clear <= best) continue;
        best = clear;
        if (heard) *heard = *n;
    }
    return best > 0.0f;
}

void opx_memory_see(OPXMemory* m, Vec2 at) {
    m->known = true;
    m->at    = at;
    m->age   = 0.0f;
}

void opx_memory_update(OPXMemory* m, float dt) {
    if (!m->known) return;
    m->age += dt;
    if (m->forgetAfter > 0.0f && m->age > m->forgetAfter) m->known = false;
}

void opx_memory_forget(OPXMemory* m) { m->known = false; }

// ── Steering ──────────────────────────────────────────────────────────────────

void opx_steer_add(OPXSteer* s, Vec2 want, float weight) { s->sum = vec2_add(s->sum, vec2_scale(want, weight)); }
Vec2 opx_steer_result(const OPXSteer* s) { return vec2_clamp_len(s->sum, 1.0f); }

// vec2_norm, but (0, 0) for two things in the same place
static Vec2 towards(Vec2 from, Vec2 to) {
    const Vec2 d = vec2_sub(to, from);
    const float length = vec2_len(d);
    return length > 1e-5f ? vec2_scale(d, 1.0f / length) : vec2_zero();
}

Vec2 opx_steer_seek(Vec2 from, Vec2 to) { return towards(from, to); }

Vec2 opx_steer_flee(Vec2 from, Vec2 danger, float safe) {
    const float distance = vec2_dist(from, danger);
    if (!(safe > 0.0f) || distance >= safe) return vec2_zero();
    return vec2_scale(towards(danger, from), 1.0f - distance / safe);
}

Vec2 opx_steer_arrive(Vec2 from, Vec2 to, float slow) {
    const float distance = vec2_dist(from, to);
    return vec2_scale(towards(from, to), slow > 0.0f ? fminf(distance / slow, 1.0f) : 1.0f);
}

Vec2 opx_steer_circle(Vec2 from, Vec2 center, float radius, float way) {
    const Vec2 in = towards(from, center);
    if (!(radius > 0.0f)) return in;
    // In or out by how far it is from the circle, and along it for the rest
    const float off = opx_clamp((vec2_dist(from, center) - radius) / (radius * 0.5f), -1.0f, 1.0f);
    const Vec2 along = vec2_scale(vec2_perp(in), opx_clamp(way, -1.0f, 1.0f) * (1.0f - fabsf(off)));
    return vec2_clamp_len(vec2_add(vec2_scale(in, off), along), 1.0f);
}

Vec2 opx_steer_apart(Vec2 from, const Vec2* others, int count, float room) {
    Vec2 sum = vec2_zero();
    for (int i = 0; i < count; i++) sum = vec2_add(sum, opx_steer_flee(from, others[i], room));
    return vec2_clamp_len(sum, 1.0f);
}

Vec2 opx_steer_path(Vec2 from, const Vec2* points, int count, int* next, float reach) {
    if (*next < 0) *next = 0;
    while (*next < count && vec2_dist(from, points[*next]) <= reach) (*next)++;
    return *next < count ? towards(from, points[*next]) : vec2_zero();
}

Vec2 opx_steer_walls(const OPXTilemap* map, Vec2 from, Vec2 heading, float ahead, uint8_t walls) {
    const Vec2 dir = towards(vec2_zero(), heading);
    OPXRayHit hit;
    if (vec2_len_sq(dir) == 0.0f || !(ahead > 0.0f) ||
        !opx_tilemap_raycast(map, from, vec2_add(from, vec2_scale(dir, ahead)), walls, &hit)) return vec2_zero();
    // Of both sides, the one with more room
    float room[2];
    Vec2 side[2] = {vec2_perp(dir), vec2_neg(vec2_perp(dir))};
    for (int i = 0; i < 2; i++) {
        OPXRayHit wall;
        const Vec2 look = vec2_norm(vec2_add(dir, side[i]));
        room[i] = opx_tilemap_raycast(map, from, vec2_add(from, vec2_scale(look, ahead * 2.0f)), walls, &wall)
                ? wall.distance : ahead * 2.0f;
    }
    const float close = 1.0f - opx_clamp01(hit.distance / ahead);
    const Vec2 away = vec2_add(side[room[1] > room[0] ? 1 : 0], vec2(hit.normal.x, hit.normal.y));
    return vec2_scale(towards(vec2_zero(), away), close);
}

// ── Turns ─────────────────────────────────────────────────────────────────────

bool opx_tokens_has(const OPXTokens* t, int who) {
    for (int i = 0; i < t->count; i++)
        if (t->holders[i] == who) return true;
    return false;
}

bool opx_tokens_take(OPXTokens* t, int who) {
    if (opx_tokens_has(t, who)) return true;
    if (t->count >= t->most || t->count >= OPX_TOKENS) return false;
    t->holders[t->count++] = who;
    return true;
}

void opx_tokens_give(OPXTokens* t, int who) {
    for (int i = 0; i < t->count; i++)
        if (t->holders[i] == who) { t->holders[i] = t->holders[--t->count]; return; }
}

// ── Choosing ──────────────────────────────────────────────────────────────────

int opx_choose(OPXScoreFn score, void* game, int who, int actions, float spread, OPXRandom* rng) {
    // Each score is asked for once: they may be slow, or have some chance in them
    float scores[OPX_CHOICES];
    if (actions > OPX_CHOICES) actions = OPX_CHOICES;
    float best = 0.0f;
    int bestAt = -1;
    for (int i = 0; i < actions; i++) {
        scores[i] = score(game, who, i);
        if (scores[i] > best) { best = scores[i]; bestAt = i; }
    }
    if (bestAt < 0 || !(spread > 0.0f)) return bestAt;
    const float least = best * (1.0f - fminf(spread, 1.0f));
    for (int i = 0; i < actions; i++)   // the worst that may still be taken hardly ever is
        scores[i] = scores[i] > 0.0f && scores[i] >= least ? scores[i] - least + best * 0.01f : 0.0f;
    const int chosen = opx_random_weighted(rng ? rng : opx_rand_shared(), scores, actions);
    return chosen >= 0 ? chosen : bestAt;
}
