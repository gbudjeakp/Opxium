#include "scripts/features.h"
#include <math.h>

// Page 6: one style for each kind of thing, and a burst or a stream of it

static const OPXParticleStyle RAIN = {
    .life = {1.2f, 1.2f}, .rise = {-30, -26}, .area = {{260, 150, 0}}, .lands = true, .bounce = 0.12f,
    .size = {1, 1}, .grow = 1, .streak = 0.035f, .from = {150, 180, 230, 150}, .to = {150, 180, 230, 60},
};
static const OPXParticleStyle FIRE = {
    .life = {0.4f, 0.9f}, .speed = {0, 10}, .spread = 2 * OPX_PI, .rise = {2, 5}, .area = {{6, 2, 0}},
    .size = {4, 8}, .from = {255, 170, 60, 255}, .to = {200, 30, 10, 0}, .turn = {0, 1.5f}, .spin = {-3, 3}, .glow = true,
};
static const OPXParticleStyle SMOKE = {
    .life = {1.5f, 3}, .speed = {0, 6}, .spread = 2 * OPX_PI, .rise = {2, 4}, .push = {{9, 0}}, .area = {{4, 1, 0}},
    .size = {4, 7}, .grow = 3, .from = {110, 110, 125, 90}, .to = {60, 60, 75, 0}, .turn = {0, 1.5f}, .spin = {-1, 1},
};
static const OPXParticleStyle SPARKS = {
    .life = {0.4f, 1.1f}, .speed = {20, 110}, .spread = 2 * OPX_PI, .rise = {4, 14}, .gravity = 26, .lands = true, .bounce = 0.5f,
    .size = {1, 2}, .grow = 0.5f, .streak = 0.03f, .from = {255, 240, 170, 255}, .to = {255, 110, 20, 0}, .glow = true,
};

bool sparks_init(Sparks* s) { return opx_particles_create(&s->particles, 3000); }

void sparks_update(Sparks* s, OpxiumEngine* engine, float dt, bool mouseFree) {
    OPXCamera* cam = &engine->camera;
    cam->projection  = OPX_PROJ_TOPDOWN_25D;
    cam->position    = vec2(0, 0);
    cam->zoom        = fmaxf(2.0f, cam->viewW / 480.0f);
    cam->heightScale = 8;

    const Vec3 fire = vec3(0, 20, 0);
    opx_particles_stream(&s->particles, &RAIN, vec3(0, 20, 28), 320, &s->rain, dt);
    opx_particles_stream(&s->particles, &FIRE, fire, 70, &s->fire, dt);
    opx_particles_stream(&s->particles, &SMOKE, vec3_add(fire, vec3(0, 0, 3)), 14, &s->smoke, dt);
    if (mouseFree && opx_action_pressed(&engine->input, "throw")) {
        Vec2 at = opx_camera_screen_to_world(cam, engine->input.mouse, 0);
        opx_particles_burst(&s->particles, &SPARKS, vec3(at.x, at.y, 0.5f), 60);
    }
    opx_particles_update(&s->particles, dt);
}

void sparks_draw(const Sparks* s, OpxiumEngine* engine) {
    static const uint8_t LOG[3] = {92, 62, 44};
    draw_world_rect(engine, -11, 19, 22, 5, LOG, OPX_LAYER_GROUND);
    opx_particles_draw(&s->particles, &engine->sprites, &engine->camera);
}
