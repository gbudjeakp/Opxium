#include "opxium/weather.h"
#include "opxium/access.h"
#include "opxium/engine.h"
#include "opxium/random.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CLOUD 512
#define MOST  6000

bool opx_weather_create(OPXWeather* w) {
    memset(w, 0, sizeof(*w));
    w->cloud = OPX_INVALID_TEXTURE;
    w->seed  = 7;
    return opx_particles_create(&w->drops, MOST);
}

void opx_weather_destroy(OPXWeather* w) {   // the picture goes with the sprites
    opx_particles_destroy(&w->drops);
    memset(w, 0, sizeof(*w));
}

void opx_weather_lightning(OPXWeather* w) { w->flash = 1; }

// 0 to 1, the same at both ends, so that the picture can be laid side by side
static float round_noise(float x, float y, int cells, uint32_t seed) {
    float sum = 0, size = 0.5f;
    for (int octave = 0; octave < 4; octave++, cells *= 2, size *= 0.5f) {
        const float u = x * (float)cells, v = y * (float)cells;
        const int x0 = (int)u, y0 = (int)v;
        float fx = u - (float)x0, fy = v - (float)y0, corner[4];
        fx = fx * fx * (3 - 2 * fx);
        fy = fy * fy * (3 - 2 * fy);
        for (int i = 0; i < 4; i++) {
            uint32_t h = (uint32_t)((x0 + (i & 1)) % cells) * 374761393u + (uint32_t)((y0 + (i >> 1)) % cells) * 668265263u + (seed + (uint32_t)octave) * 2246822519u;
            h = (h ^ (h >> 13)) * 1274126177u;
            corner[i] = (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
        }
        const float top = corner[0] + (corner[1] - corner[0]) * fx, low = corner[2] + (corner[3] - corner[2]) * fx;
        sum += (top + (low - top) * fy) * size;
    }
    return sum / 0.9375f;
}

static void make_cloud(OPXWeather* w, OpxiumEngine* engine) {
    unsigned char* pixels = malloc(CLOUD * CLOUD * 4);
    if (!pixels) return;
    for (int y = 0; y < CLOUD; y++)
        for (int x = 0; x < CLOUD; x++) {
            unsigned char* p = pixels + (y * CLOUD + x) * 4;
            const float n = round_noise((float)x / CLOUD, (float)y / CLOUD, 4, 11);
            p[0] = p[1] = p[2] = 255;
            p[3] = (unsigned char)(255.0f * opx_clamp01((n - 0.25f) * 1.6f));
        }
    w->cloud = opx_texture_create(&engine->sprites, CLOUD, CLOUD, pixels);
    free(pixels);
}

static float towards(float now, float to, float step) { return now < to ? fminf(now + step, to) : fmaxf(now - step, to); }

static float random01(OPXWeather* w) {
    w->seed = w->seed * 1664525u + 1013904223u;
    return (float)(w->seed >> 8) / 16777216.0f;
}

// A point of the ground that can be seen, or nearly
static Vec2 somewhere(OPXWeather* w, const OPXCamera* cam, float more) {
    const Vec2 screen = vec2((random01(w) * (1 + 2 * more) - more) * cam->viewW, (random01(w) * (1 + 2 * more) - more) * cam->viewH);
    return opx_camera_screen_to_world(cam, screen, 0);
}

static int due(float perSecond, float* owed, float dt) {
    *owed += perSecond * dt;
    const int n = (int)fminf(*owed, MOST / 4);
    *owed -= floorf(*owed);
    return n;
}

// Darker at night: these lie over the light of the scene
static void in_light(const OpxiumEngine* engine, uint8_t color[4], const uint8_t day[3]) {
    for (int i = 0; i < 3; i++) color[i] = (uint8_t)((float)day[i] * (0.12f + 0.88f * (float)((engine->screen.ambient >> (16 - i * 8)) & 0xFF) / 255.0f));
}

static void let_fall(OPXWeather* w, const OpxiumEngine* engine, const OPXCamera* cam, float dt);

void opx_weather_update(OPXWeather* w, OpxiumEngine* engine, float dt) {
    if (dt <= 0) return;
    const float step = dt / (w->change > 0 ? w->change : 4);
    w->now.rain = towards(w->now.rain, opx_clamp01(w->rain), step);
    w->now.snow = towards(w->now.snow, opx_clamp01(w->snow), step);
    w->now.fog  = towards(w->now.fog, opx_clamp01(w->fog), step);
    w->now.wind = vec2_lerp(w->now.wind, w->wind, 1 - expf(-dt * 1.5f));
    w->flash    = fmaxf(w->flash - dt * (w->flash > 0.6f ? 6.0f : 1.5f), 0);
    for (int i = 0; i < 2; i++) w->drift[i] = vec2_add(w->drift[i], vec2_scale(w->now.wind, dt * (i ? 0.6f : 0.35f)));

    opx_particles_update(&w->drops, dt);
    if (engine->viewCount < 2) let_fall(w, engine, &engine->camera, dt);
    for (int i = 0; engine->viewCount > 1 && i < engine->viewCount; i++) let_fall(w, engine, &engine->views[i].camera, dt);
}

static void let_fall(OPXWeather* w, const OpxiumEngine* engine, const OPXCamera* cam, float dt) {
    if (cam->viewW <= 0 || cam->viewH <= 0) return;
    const float zoom = cam->zoom > 0 ? cam->zoom : 1, full = cam->viewW * cam->viewH / 480000.0f;   // 1 on 800 x 600
    const bool side = cam->projection == OPX_PROJ_FLAT || cam->heightScale <= 0;   // nothing has a height: down is down the screen
    const float perLevel = side ? 1 : cam->heightScale;

    static const OPXParticleStyle SPLASH = {.life = {0.12f, 0.2f}, .speed = {6, 18}, .spread = OPX_TAU, .size = {1, 1}, .from = {190, 215, 240, 150}};
    OPXParticleStyle rain = {.size = {1.0f, 1.4f}, .from = {175, 200, 235, 150}, .to = {175, 200, 235, 130}, .streak = 0.03f, .overlay = true};
    in_light(engine, rain.from, (const uint8_t[3]){175, 200, 235});
    memcpy(rain.to, rain.from, 3);
    rain.then      = side ? NULL : &SPLASH;
    rain.thenCount = 2;
    for (int n = due(w->now.rain * 1100 * full, &w->owedRain, dt); n > 0; n--) {
        const float life = 0.25f + random01(w) * 0.25f, fall = (620 + random01(w) * 160) / zoom;   // the same on the screen at any zoom
        const Vec2 end = somewhere(w, cam, side ? 0.3f : 0.1f);
        rain.life = (OPXRange){life, life};
        rain.push = vec2(0, 0);
        Vec3 from = vec3(end.x - w->now.wind.x * life, end.y - w->now.wind.y * life, 0);
        if (side) from.y -= fall * life;
        else from.z = fall * life / perLevel;
        if (!opx_particles_throw(&w->drops, &rain, from, vec3(w->now.wind.x, w->now.wind.y + (side ? fall : 0), side ? 0 : -fall / perLevel))) break;
    }

    OPXParticleStyle snow = {.size = {1.0f, 2.6f}, .from = {255, 255, 255, 230}, .to = {255, 255, 255, 0}, .grow = 0.8f, .fadeIn = 0.15f, .overlay = true};
    in_light(engine, snow.from, (const uint8_t[3]){255, 255, 255});
    memcpy(snow.to, snow.from, 3);
    for (int n = due(w->now.snow * 110 * full, &w->owedSnow, dt); n > 0; n--) {
        const float life = 3 + random01(w) * 3, fall = (30 + random01(w) * 40) / zoom, sway = (random01(w) * 2 - 1) * 14 / zoom;
        const Vec2 end = somewhere(w, cam, 0.25f);
        snow.life = (OPXRange){life, life};
        Vec3 from = vec3(end.x - w->now.wind.x * life * 0.7f, end.y - w->now.wind.y * life * 0.7f, 0);
        if (side) from.y -= fall * life;
        else from.z = fall * life / perLevel;
        if (!opx_particles_throw(&w->drops, &snow, from, vec3(w->now.wind.x * 0.7f + sway, w->now.wind.y * 0.7f + (side ? fall : 0), side ? 0 : -fall / perLevel))) break;
    }
}

void opx_weather_draw(OPXWeather* w, OpxiumEngine* engine) {
    if (!engine->spritesReady) return;
    const OPXCamera* cam = &engine->camera;
    opx_particles_draw(&w->drops, &engine->sprites, cam);
    if (w->now.fog > 0) {
        if (w->cloud.id == OPX_INVALID_TEXTURE.id) make_cloud(w, engine);
        const Vec2 origin = opx_camera_world_to_screen(cam, vec3(0, 0, 0));
        for (int layer = 0; layer < 2 && w->cloud.id != OPX_INVALID_TEXTURE.id; layer++) {
            const float size = CLOUD * (layer ? 1.5f : 2.5f);
            // It lies in the world, so walking goes through it
            float x = fmodf(origin.x + w->drift[layer].x * cam->zoom, size), y = fmodf(origin.y + w->drift[layer].y * cam->zoom, size);
            if (x > 0) x -= size;
            if (y > 0) y -= size;
            for (float top = y; top < cam->viewH; top += size)
                for (float left = x; left < cam->viewW; left += size) {
                    OPXSpriteDraw d = opx_sprite(w->cloud, left, top);
                    d.origin   = vec2(0, 0);
                    d.size     = vec2(size, size);
                    in_light(engine, d.color, (const uint8_t[3]){205, 212, 222});
                    d.color[3] = (uint8_t)(w->now.fog * (layer ? 120 : 190));
                    d.layer    = OPX_LAYER_OVERLAY;
                    d.depth    = FLT_MAX / 4;
                    opx_sprite_draw(&engine->sprites, &d);
                }
        }
    }
    const float strength = w->flash * (opx_access()->noFlashes ? 0.12f : 0.75f);
    if (strength > 0.01f)
        opx_sprites_rect(&engine->sprites, 0, 0, cam->viewW, cam->viewH, 235, 240, 255, (uint8_t)(255 * strength), OPX_LAYER_OVERLAY, FLT_MAX / 2);
}
