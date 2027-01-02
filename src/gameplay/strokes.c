#include "opxium/strokes.h"
#include "opxium/random.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PATH_MOST 256   // points of an arc or a bolt

static float or_else(float v, float usual) { return v != 0.0f ? v : usual; }

static void tint(OPXSpriteDraw* s, uint32_t from, uint32_t to, float t, float alpha) {
    for (int i = 0; i < 3; i++) {
        const int shift = 16 - 8 * i;
        s->color[i] = (uint8_t)(opx_lerp((float)(from >> shift & 255), (float)(to >> shift & 255), t) + 0.5f);
    }
    s->color[3] = (uint8_t)(opx_clamp01(alpha) * 255.0f + 0.5f);
}

// How many screen pixels a world unit is, across
static float scale_of(const OPXCamera* cam) {
    const Vec2 a = opx_camera_world_to_screen(cam, vec3(0, 0, 0)), b = opx_camera_world_to_screen(cam, vec3(1, 0, 0));
    return vec2_dist(a, b);
}

// Points on the screen
static void draw_line(OpxiumEngine* engine, const Vec2* p, int count, bool closed, const OPXStroke* st, float scale) {
    const int pieces = closed && count > 2 ? count : count - 1;
    float total = 0.0f;
    for (int i = 0; i < pieces; i++) total += vec2_dist(p[i], p[(i + 1) % count]);
    if (!(total > 0.01f)) return;

    const uint32_t color = st->color ? st->color : 0xFFFFFF, end = st->colorEnd ? st->colorEnd : color;
    const float width = or_else(st->width, 1.0f) * scale;
    const bool pictured = st->art && st->art->frameCount > 0;
    OPXSpriteDraw s = opx_sprite(pictured ? st->art->texture : engine->sprites.whiteTexture, 0, 0);
    const OPXRect frame = pictured ? opx_sheet_frame(&st->art->sheet, st->artFrame) : (OPXRect){0, 0, 1, 1};
    const float repeat = pictured && st->artLength > 0.0f ? st->artLength * scale : total;
    s.origin = vec2(0, 0.5f);
    s.blend  = st->blend;
    s.layer  = st->ground ? OPX_LAYER_GROUND : OPX_LAYER_OVERLAY;
    s.depth  = 1e9f;

    float gone = 0.0f;
    for (int i = 0; i < pieces; i++) {
        const Vec2 a = p[i], b = p[(i + 1) % count];
        const float length = vec2_dist(a, b);
        if (length < 0.01f) continue;
        const Vec2 dir = vec2_scale(vec2_sub(b, a), 1.0f / length);
        // Long enough that no gap shows on the outside of the next corner
        float more = 0.0f;
        if (i + 1 < pieces || closed) {
            const Vec2 next = vec2_dir(b, p[(i + 2) % count]);
            more = width * 0.5f * fminf(tanf(fminf(fabsf(vec2_angle_between(dir, next)) * 0.5f, 1.2f)), 1.0f);
        }
        s.rotation = vec2_angle(dir);
        // A picture is cut where it starts again
        for (float at = 0.0f; at < length - 0.001f;) {
            float into = pictured ? fmodf(gone + at, repeat) : 0.0f;
            if (repeat - into < 0.01f) into = 0.0f;
            const float part = pictured ? fminf(repeat - into, length - at) : length;
            const float t = opx_clamp01((gone + at + part * 0.5f) / total);
            const bool last = at + part >= length - 0.001f;
            const Vec2 from = vec2_add(a, vec2_scale(dir, at));
            s.pos  = from;
            s.size = vec2(part + (last && !pictured ? more : 0.0f), fmaxf(width * (1.0f - opx_clamp01(st->taper) * t), 1.0f));
            s.src  = pictured ? (OPXRect){frame.x + frame.w * into / repeat, frame.y, frame.w * part / repeat, frame.h} : frame;
            tint(&s, color, end, t, (1.0f - st->clear) * (1.0f - opx_clamp01(st->fade) * t));
            if (s.color[3] > 0) opx_sprite_draw(&engine->sprites, &s);
            at += fmaxf(part, 0.01f);
        }
        gone += length;
    }
}

void opx_draw_path(OpxiumEngine* engine, const Vec3* points, int count, const OPXStroke* style) {
    static const OPXStroke PLAIN;
    Vec2 some[PATH_MOST];
    if (!style) style = &PLAIN;
    if (count < 2) return;
    Vec2* screen = count <= PATH_MOST ? some : malloc(sizeof(Vec2) * (size_t)count);
    if (!screen) return;
    for (int i = 0; i < count; i++) screen[i] = opx_camera_world_to_screen(&engine->camera, points[i]);
    draw_line(engine, screen, count, style->closed, style, scale_of(&engine->camera));
    if (screen != some) free(screen);
}

void opx_draw_arc(OpxiumEngine* engine, Vec3 center, float radius, float start, float sweep, const OPXStroke* style) {
    static const OPXStroke PLAIN;
    Vec2 screen[PATH_MOST];
    if (!style) style = &PLAIN;
    const float scale = scale_of(&engine->camera);
    const bool whole = fabsf(sweep) >= OPX_TAU - 0.001f;
    // A piece for every few pixels
    int pieces = (int)(fminf(fabsf(sweep), OPX_TAU) * sqrtf(fmaxf(radius * scale, 1.0f)) * 1.5f) + 3;
    if (pieces > PATH_MOST - 1) pieces = PATH_MOST - 1;
    const int count = whole ? pieces : pieces + 1;
    for (int i = 0; i < count; i++) {
        const Vec2 d = vec2_from_angle(start + (whole ? OPX_TAU : sweep) * (float)i / (float)pieces);
        screen[i] = opx_camera_world_to_screen(&engine->camera, vec3(center.x + d.x * radius, center.y + d.y * radius, center.z));
    }
    draw_line(engine, screen, count, whole, style, scale);
}

// ── Trails ────────────────────────────────────────────────────────────────────

void opx_trail_add(OPXTrail* t, Vec3 at) {
    // The newest follows the thing; it is left behind once the one before is far enough away
    if (t->count >= 2 && vec3_dist(t->points[1], at) < or_else(t->spacing, 1.0f)) {
        t->points[0] = at;
        t->ages[0] = 0.0f;
        return;
    }
    const int kept = t->count < OPX_TRAIL_POINTS ? t->count : OPX_TRAIL_POINTS - 1;
    memmove(t->points + 1, t->points, sizeof(t->points[0]) * (size_t)kept);
    memmove(t->ages + 1, t->ages, sizeof(t->ages[0]) * (size_t)kept);
    t->points[0] = at;
    t->ages[0]   = 0.0f;
    t->count     = kept + 1;
}

void opx_trail_break(OPXTrail* t) { t->count = 0; }

void opx_trail_update(OPXTrail* t, float dt) {
    const float seconds = or_else(t->seconds, 0.3f);
    for (int i = 0; i < t->count; i++) t->ages[i] += dt;
    while (t->count > 0 && t->ages[t->count - 1] > seconds) t->count--;
}

void opx_trail_draw(OpxiumEngine* engine, const OPXTrail* t, const OPXStroke* style) {
    opx_draw_path(engine, t->points, t->count, style);
}

// ── Lightning ─────────────────────────────────────────────────────────────────

void opx_bolt_points(Vec2 from, Vec2 to, float jitter, uint32_t seed, Vec2* out, int count) {
    if (count < 2) return;
    OPXRandom rng = opx_random_make(seed);
    // How far each place is off the straight line. Halfway points are moved aside, then the halves'
    // halfway points half as far, and so on.
    float off[PATH_MOST + 1] = {0};
    const int last = count - 1 < PATH_MOST ? count - 1 : PATH_MOST;
    float amount = vec2_dist(from, to) * jitter;
    int step = 1;
    while (step < last) step *= 2;
    for (; step > 1; step /= 2, amount *= 0.5f)
        for (int i = step / 2; i < last; i += step) {
            const float after = i + step / 2 < last ? off[i + step / 2] : 0.0f;
            off[i] = (off[i - step / 2] + after) * 0.5f + opx_random_float(&rng, -amount, amount);
        }
    const Vec2 side = vec2_perp(vec2_dir(from, to));
    for (int i = 0; i < count; i++) {
        const float t = (float)i / (float)(count - 1);
        out[i] = vec2_add(vec2_lerp(from, to, t), vec2_scale(side, off[(int)(t * (float)last + 0.5f)]));
    }
}

static void draw_bolt(OpxiumEngine* engine, Vec2 from, Vec2 to, const OPXBolt* st, uint32_t seed, float scale, float part, int branches) {
    Vec2 p[33];
    int count = (int)(vec2_dist(from, to) / 10.0f) + 3;
    if (count > 33) count = 33;
    opx_bolt_points(from, to, or_else(st->jitter, 0.15f), seed, p, count);
    const float width = or_else(st->width, 1.5f) * part, edge = or_else(st->edge, 4.0f);
    OPXStroke line = {.width = width * edge, .taper = part < 1.0f ? 1.0f : 0.0f, .color = st->edgeColor ? st->edgeColor : 0x4070FF,
                      .clear = 0.6f, .blend = st->blend == OPX_BLEND_ALPHA ? OPX_BLEND_ADD : st->blend};
    if (edge > 1.0f) {
        draw_line(engine, p, count, false, &line, scale);
        line.width = width * (1.0f + edge) * 0.5f;   // brighter towards the core
        draw_line(engine, p, count, false, &line, scale);
    }
    line.width = width;
    line.color = st->color ? st->color : 0xFFFFFF;
    line.clear = 0.0f;
    line.blend = OPX_BLEND_ALPHA;
    draw_line(engine, p, count, false, &line, scale);

    OPXRandom rng = opx_random_make(seed ^ 0x9E3779B9u);
    for (int i = 0; i < branches; i++) {
        const int at = opx_random_int(&rng, 1, count - 2);
        const Vec2 rest = vec2_sub(to, p[at]);
        const float turn = opx_random_sign(&rng) * opx_random_float(&rng, 0.3f, 0.9f);
        const Vec2 tip = vec2_add(p[at], vec2_scale(vec2_rotate(rest, turn), opx_random_float(&rng, 0.3f, 0.6f)));
        draw_bolt(engine, p[at], tip, st, opx_random_u32(&rng), scale, part * 0.6f, 0);
    }
}

void opx_draw_bolt(OpxiumEngine* engine, Vec3 from, Vec3 to, const OPXBolt* style, uint32_t seed) {
    static const OPXBolt USUAL;
    if (!style) style = &USUAL;
    const float jumps = or_else(style->jumps, 15.0f);
    // The game's time, so it stands still while the game is paused
    const uint32_t shape = jumps > 0.0f ? (uint32_t)(engine->gameTime * (double)jumps) : 0u;
    const Vec2 a = opx_camera_world_to_screen(&engine->camera, from), b = opx_camera_world_to_screen(&engine->camera, to);
    if (vec2_dist(a, b) < 1.0f) return;
    draw_bolt(engine, a, b, style, seed * 2654435761u + shape * 40503u, scale_of(&engine->camera), 1.0f, style->branches);
}

// ── After-images ──────────────────────────────────────────────────────────────

void opx_ghosts_update(OPXGhosts* g, bool leaving, const OPXArtPlayer* player, Vec3 feet, bool flipX, float dt) {
    const float seconds = or_else(g->seconds, 0.3f);
    int gone = 0;
    for (int i = 0; i < g->count; i++) {
        g->images[i].age += dt;
        if (g->images[i].age >= seconds) gone = i + 1;
    }
    g->count -= gone;
    memmove(g->images, g->images + gone, sizeof(g->images[0]) * (size_t)g->count);

    g->wait -= dt;
    if (!leaving) { g->wait = 0.0f; return; }
    if (!(dt > 0.0f) || g->wait > 0.0f || !player->art) return;
    g->wait = or_else(g->every, 0.05f);
    if (g->count == OPX_GHOSTS) memmove(g->images, g->images + 1, sizeof(g->images[0]) * (size_t)(--g->count));
    g->images[g->count].art   = player->art;
    g->images[g->count].frame = opx_art_frame(player);
    g->images[g->count].feet  = feet;
    g->images[g->count].flipX = flipX;
    g->images[g->count].age   = 0.0f;
    g->count++;
}

void opx_ghosts_draw(OpxiumEngine* engine, const OPXGhosts* g) {
    const OPXCamera* cam = &engine->camera;
    const float seconds = or_else(g->seconds, 0.3f);
    const uint32_t color = g->color ? g->color : 0xFFFFFF;
    for (int i = 0; i < g->count; i++) {
        const OPXArt* art = g->images[i].art;
        if (g->images[i].frame >= art->frameCount) continue;   // the file was read again
        const Vec2 at = opx_camera_world_to_screen(cam, g->images[i].feet);
        OPXSpriteDraw s = opx_sprite_frame(art->texture, &art->sheet, g->images[i].frame, roundf(at.x), roundf(at.y), cam->zoom);
        s.origin = vec2(0.5f, 1.0f);
        s.depth  = opx_camera_depth(cam, g->images[i].feet);
        s.flipX  = g->images[i].flipX;
        s.blend  = g->blend;
        tint(&s, color, color, 0.0f, (1.0f - g->clear) * (1.0f - g->images[i].age / seconds));
        opx_sprite_draw(&engine->sprites, &s);
    }
}
