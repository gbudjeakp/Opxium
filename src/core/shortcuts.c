#include "opxium/shortcuts.h"
#include "opxium/raycast.h"
#include "opxium/tween.h"
#include <math.h>
#include <stdio.h>

Vec2 opx_world_to_screen(const OpxiumEngine* engine, Vec3 world) { return opx_camera_world_to_screen(&engine->camera, world); }
Vec2 opx_screen_to_world(const OpxiumEngine* engine, Vec2 screen) { return opx_camera_screen_to_world(&engine->camera, screen, 0); }
Vec2 opx_mouse_screen(const OpxiumEngine* engine) { return engine->input.mouse; }
Vec2 opx_mouse_world(const OpxiumEngine* engine) { return opx_screen_to_world(engine, engine->input.mouse); }

OPXTilemap* opx_scene_map(OpxiumEngine* engine) {
    return engine->sceneLoaded && engine->scene.hasMap ? &engine->scene.map : NULL;
}

OPXTileCoord opx_mouse_tile(const OpxiumEngine* engine) {
    if (!engine->sceneLoaded || !engine->scene.hasMap) return (OPXTileCoord){-1, -1};
    OPXTileCoord tile;
    if (engine->scene.map.tiles && opx_tilemap_pick(&engine->scene.map, &engine->camera, engine->input.mouse, &tile)) return tile;
    return opx_tilemap_world_to_tile(&engine->scene.map, opx_mouse_world(engine));   // off the map
}

OPXTile* opx_mouse_tile_at(const OpxiumEngine* engine, OPXTileCoord* coord) {
    OPXTileCoord c = opx_mouse_tile(engine);
    if (coord) *coord = c;
    return engine->sceneLoaded && engine->scene.hasMap ? opx_tilemap_at(&engine->scene.map, c.x, c.y) : NULL;
}

void opx_camera_track_in(OpxiumEngine* engine, Vec2 target, OPXRect bounds, float dt) {
    opx_camera_follow(&engine->camera, target, dt, 8.0f);
    if (bounds.w > 0 && bounds.h > 0) opx_camera_clamp(&engine->camera, opx_rect_min(bounds), opx_rect_max(bounds));
}

void opx_camera_track(OpxiumEngine* engine, Vec2 target, float dt) {
    OPXRect none = {0, 0, 0, 0};
    opx_camera_track_in(engine, target, engine->sceneLoaded && engine->scene.hasMap ? opx_tilemap_bounds(&engine->scene.map) : none, dt);
}

void opx_split_screen(OpxiumEngine* engine, int parts) {
    static const OPXRect TWO[] = {{0, 0, 0.5f, 1}, {0.5f, 0, 0.5f, 1}};
    static const OPXRect FOUR[] = {{0, 0, 0.5f, 0.5f}, {0.5f, 0, 0.5f, 0.5f}, {0, 0.5f, 0.5f, 0.5f}, {0.5f, 0.5f, 0.5f, 0.5f}};
    engine->viewCount = parts < 2 ? 0 : parts > OPX_MAX_VIEWS ? OPX_MAX_VIEWS : parts;
    for (int i = 0; i < engine->viewCount; i++) {
        engine->views[i].camera = engine->camera;
        engine->views[i].part   = engine->viewCount == 2 ? TWO[i] : FOUR[i];
    }
    opx_views_measure(engine);
}

void opx_views_measure(OpxiumEngine* engine) {
    for (int i = 0; i < engine->viewCount; i++) {
        engine->views[i].camera.viewW = engine->views[i].part.w * engine->camera.viewW;
        engine->views[i].camera.viewH = engine->views[i].part.h * engine->camera.viewH;
    }
}

OPXRect opx_view_rect(const OpxiumEngine* engine, int view) {
    const float w = engine->camera.viewW, h = engine->camera.viewH;
    if (view < 0 || view >= engine->viewCount) return (OPXRect){0, 0, w, h};
    const OPXRect p = engine->views[view].part;
    return (OPXRect){p.x * w, p.y * h, p.w * w, p.h * h};
}

int opx_view_at(const OpxiumEngine* engine, Vec2 screen) {
    for (int i = 0; i < (engine->viewCount > 1 ? engine->viewCount : 1); i++) {
        const OPXRect r = opx_view_rect(engine, i);
        if (screen.x >= r.x && screen.y >= r.y && screen.x < r.x + r.w && screen.y < r.y + r.h) return i;
    }
    return -1;
}

Vec2 opx_view_to_world(const OpxiumEngine* engine, int view, Vec2 screen) {
    if (view < 0 || view >= engine->viewCount) return opx_screen_to_world(engine, screen);
    const OPXRect r = opx_view_rect(engine, view);
    return opx_camera_screen_to_world(&engine->views[view].camera, vec2(screen.x - r.x, screen.y - r.y), 0);
}

void opx_camera_shake(OpxiumEngine* engine, float amount) { opx_shake_add(&engine->cameraShake, amount); }

void opx_draw_art_frame(OpxiumEngine* engine, const OPXArt* art, int frame, Vec3 feet, bool flipX) {
    if (!art) return;
    const OPXCamera* cam = &engine->camera;
    Vec2 at = opx_camera_world_to_screen(cam, feet);
    OPXSpriteDraw s = opx_sprite_frame(art->texture, &art->sheet, frame, roundf(at.x), roundf(at.y), cam->zoom);
    s.origin = vec2(0.5f, 1.0f);
    s.depth  = opx_camera_depth(cam, feet);
    s.flipX  = flipX;
    s.layer  = OPX_LAYER_OBJECTS;
    opx_sprite_draw(&engine->sprites, &s);
}

static void screen_box(OpxiumEngine* engine, Vec2 a, Vec2 b, uint32_t color, float alpha, int layer, float depth) {
    opx_sprites_rect(&engine->sprites, fminf(a.x, b.x), fminf(a.y, b.y), fabsf(b.x - a.x), fabsf(b.y - a.y),
                     (uint8_t)(color >> 16), (uint8_t)(color >> 8), (uint8_t)color, (uint8_t)(opx_clamp01(alpha) * 255.0f),
                     layer, depth);
}

void opx_draw_box(OpxiumEngine* engine, OPXRect world, uint32_t color, float alpha, int layer) {
    Vec2 a = opx_world_to_screen(engine, vec3(world.x, world.y, 0));
    Vec2 b = opx_world_to_screen(engine, vec3(world.x + world.w, world.y + world.h, 0));
    screen_box(engine, a, b, color, alpha, layer, opx_camera_depth(&engine->camera, vec3(world.x, world.y + world.h, 0)));
}

void opx_draw_outline(OpxiumEngine* engine, OPXRect world, uint32_t color, float thickness, int layer) {
    Vec2 a = opx_world_to_screen(engine, vec3(world.x, world.y, 0));
    Vec2 b = opx_world_to_screen(engine, vec3(world.x + world.w, world.y + world.h, 0));
    float t = fmaxf(thickness, 1.0f), depth = 1e9f;
    screen_box(engine, a, vec2(b.x, a.y + t), color, 1, layer, depth);
    screen_box(engine, vec2(a.x, b.y - t), b, color, 1, layer, depth);
    screen_box(engine, a, vec2(a.x + t, b.y), color, 1, layer, depth);
    screen_box(engine, vec2(b.x - t, a.y), b, color, 1, layer, depth);
}

void opx_draw_line(OpxiumEngine* engine, Vec2 from, Vec2 to, uint32_t color, float thickness, int layer) {
    Vec2 a = opx_world_to_screen(engine, vec3(from.x, from.y, 0));
    Vec2 b = opx_world_to_screen(engine, vec3(to.x, to.y, 0));
    float length = vec2_dist(a, b);
    if (length < 0.01f) return;
    // A thin rectangle from a, turned to point at b
    OPXSpriteDraw s = opx_sprite(engine->sprites.whiteTexture, a.x, a.y);
    s.src      = (OPXRect){0, 0, 1, 1};
    s.size     = vec2(length, fmaxf(thickness, 1.0f));
    s.origin   = vec2(0, 0.5f);
    s.rotation = vec2_angle(vec2_sub(b, a));
    s.color[0] = (uint8_t)(color >> 16); s.color[1] = (uint8_t)(color >> 8); s.color[2] = (uint8_t)color; s.color[3] = 255;
    s.layer    = layer;
    s.depth    = 1e9f;
    opx_sprite_draw(&engine->sprites, &s);
}

// ── Time ──────────────────────────────────────────────────────────────────────

void opx_pause(OpxiumEngine* engine, bool paused) { engine->paused = paused; }

bool opx_is_paused(const OpxiumEngine* engine) { return engine->paused; }

void opx_time_scale(OpxiumEngine* engine, float scale) { engine->timeScale = scale > 0.0f ? scale : 0.0f; }

void opx_hit_stop(OpxiumEngine* engine, float seconds) {
    if (seconds > engine->hitStop) engine->hitStop = seconds;
}

double opx_game_time(const OpxiumEngine* engine) { return engine->gameTime; }

// ── Fading the screen ─────────────────────────────────────────────────────────

static void fade_to(OpxiumEngine* engine, float target, float seconds) {
    engine->fadeTarget = target;
    engine->fadeSpeed = seconds > 0.0f ? 1.0f / seconds : 0.0f;
    if (seconds <= 0.0f) engine->fade = target;
}

void opx_fade_out(OpxiumEngine* engine, float seconds, uint32_t color) {
    engine->fadeColor = color;
    fade_to(engine, 1.0f, seconds);
}

void opx_fade_in(OpxiumEngine* engine, float seconds) { fade_to(engine, 0.0f, seconds); }

void opx_fade_to_scene(OpxiumEngine* engine, const char* scene, float seconds) {
    if (!scene) return;
    snprintf(engine->fadeScene, sizeof(engine->fadeScene), "%s", scene);
    opx_fade_out(engine, seconds * 0.5f, engine->fade > 0.0f ? engine->fadeColor : 0x000000);
    engine->fadeSpeed = seconds > 0.0f ? 2.0f / seconds : 0.0f;   // half the time each way
}

void opx_fade_style(OpxiumEngine* engine, OPXWipe wipe) { engine->wipe = (int)wipe; }
void opx_wipe_centre(OpxiumEngine* engine, Vec2 screen) { engine->wipeCentre = screen; }

bool opx_fading(const OpxiumEngine* engine) {
    return engine->fade != engine->fadeTarget || engine->fadeScene[0] != '\0';
}

float opx_fade_amount(const OpxiumEngine* engine) { return engine->fade; }

void opx_fade_update(OpxiumEngine* engine, float realDt) {
    float step = engine->fadeSpeed > 0.0f ? engine->fadeSpeed * realDt : 1.0f;
    if (engine->fade < engine->fadeTarget) engine->fade = fminf(engine->fade + step, engine->fadeTarget);
    else if (engine->fade > engine->fadeTarget) engine->fade = fmaxf(engine->fade - step, engine->fadeTarget);
    if (engine->fadeScene[0] && engine->fade >= 1.0f && !opx_loading(engine)) {   // covered and all there: change, then come back
        opx_scene_change(engine, engine->fadeScene);
        engine->fadeScene[0] = '\0';
        engine->fadeTarget = 0.0f;
    }
}

// ── Music ─────────────────────────────────────────────────────────────────────

void opx_redraw(OpxiumEngine* engine, float seconds) {
    double until = glfwGetTime() + fmax(seconds, 0.0);
    if (until > engine->redrawUntil) engine->redrawUntil = until;
}

void opx_music_play(OpxiumEngine* engine, const char* relative, float fadeSeconds) {
    OPXSoundHandle next = opx_assets_music(engine, relative);
    if (next.id == OPX_INVALID_SOUND.id) return;
    if (next.id == engine->music.id && opx_sound_is_playing(engine->audio, next)) return;   // playing already
    if (engine->music.id != OPX_INVALID_SOUND.id) opx_sound_stop_faded(engine->audio, engine->music, fadeSeconds);
    opx_sound_set_looping(engine->audio, next, true);
    opx_sound_play_faded(engine->audio, next, fadeSeconds);
    engine->music = next;
}

void opx_music_stop(OpxiumEngine* engine, float fadeSeconds) {
    if (engine->music.id == OPX_INVALID_SOUND.id) return;
    opx_sound_stop_faded(engine->audio, engine->music, fadeSeconds);
    engine->music = OPX_INVALID_SOUND;
}
