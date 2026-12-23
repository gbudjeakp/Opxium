// Unit tests for particles (no GPU needed)
#include "opxium/opxium.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

static void run(OPXParticles* ps, float seconds) {
    for (int i = 0; i < (int)roundf(seconds * 60.0f); i++) opx_particles_update(ps, 1.0f / 60.0f);
}

static void test_burst_and_life(void) {
    OPXParticles ps;
    CHECK(!opx_particles_create(&ps, 0));
    CHECK(opx_particles_create(&ps, 100));

    const OPXParticleStyle style = {.life = {0.5f, 1.0f}, .speed = {10, 20}, .angle = 0, .spread = 1.0f, .area = {{4, 2, 1}}};
    CHECK(opx_particles_burst(&ps, &style, vec3(50, 60, 5), 80) == 80);
    for (int i = 0; i < ps.count; i++) {
        const OPXParticle* p = &ps.items[i];
        CHECK(p->life >= 0.5f && p->life <= 1.0f);
        CHECK(fabsf(p->position.x - 50) <= 4 && fabsf(p->position.y - 60) <= 2 && fabsf(p->position.z - 5) <= 1);
        float speed = vec2_len(vec2(p->velocity.x, p->velocity.y));
        CHECK(speed >= 9.999f && speed <= 20.001f);
        CHECK(fabsf(atan2f(p->velocity.y, p->velocity.x)) <= 0.501f);   // half the fan to each side
    }
    CHECK(opx_particles_burst(&ps, &style, vec3(0, 0, 0), 50) == 20);   // full
    CHECK(opx_particles_burst(&ps, &style, vec3(0, 0, 0), -5) == 0);

    run(&ps, 0.45f);
    CHECK(ps.count == 100);
    run(&ps, 0.6f);
    CHECK(ps.count == 0);

    opx_particles_burst(&ps, &style, vec3(0, 0, 0), 5);
    opx_particles_clear(&ps);
    CHECK(ps.count == 0);
    opx_particles_destroy(&ps);
    CHECK(opx_particles_burst(&ps, &style, vec3(0, 0, 0), 5) == 0);   // harmless afterwards
}

static void test_defaults(void) {
    OPXParticles ps;
    opx_particles_create(&ps, 10);
    const OPXParticleStyle plain = {0};
    opx_particles_burst(&ps, &plain, vec3(0, 0, 0), 1);
    const OPXParticle* p = &ps.items[0];
    CHECK(near(p->life, 1) && near(p->size, 1));
    CHECK(p->style.from[0] == 255 && p->style.from[3] == 255);
    CHECK(p->style.to[0] == 255 && p->style.to[3] == 0);       // fades away in its own colour
    const OPXParticleStyle fixed = {.life = {3, 3}};
    opx_particles_burst(&ps, &fixed, vec3(0, 0, 0), 1);
    CHECK(near(ps.items[1].life, 3));
    opx_particles_destroy(&ps);
}

static void test_order_and_repeat(void) {
    OPXParticles a, b;
    opx_particles_create(&a, 200);
    opx_particles_create(&b, 200);
    const OPXParticleStyle style = {.life = {0.1f, 1.0f}, .speed = {5, 50}, .spread = 6};
    opx_particles_burst(&a, &style, vec3(0, 0, 0), 100);
    opx_particles_burst(&b, &style, vec3(0, 0, 0), 100);
    for (int i = 0; i < 100; i++) a.items[i].size = b.items[i].size = (float)(i + 1);
    run(&a, 0.5f);
    run(&b, 0.5f);
    CHECK(a.count > 10 && a.count < 90 && a.count == b.count);
    for (int i = 0; i < a.count; i++) {
        CHECK(near(a.items[i].position.x, b.items[i].position.x));   // the same seed, the same picture
        CHECK(i == 0 || a.items[i].size > a.items[i - 1].size);      // still the oldest first
    }
    opx_particles_destroy(&a);
    opx_particles_destroy(&b);
}

static void test_stream(void) {
    // The same number at any frame rate
    const int rates[] = {30, 60, 144};
    for (int r = 0; r < 3; r++) {
        OPXParticles ps;
        opx_particles_create(&ps, 1000);
        const OPXParticleStyle style = {.life = {100, 100}};
        float owed = 0;
        for (int i = 0; i < rates[r] * 2; i++) opx_particles_stream(&ps, &style, vec3(0, 0, 0), 50, &owed, 1.0f / (float)rates[r]);
        CHECK(ps.count >= 99 && ps.count <= 100);
        opx_particles_stream(&ps, &style, vec3(0, 0, 0), 1e30f, &owed, 1);   // only until it is full
        CHECK(ps.count == 1000);
        opx_particles_destroy(&ps);
    }
}

static void test_landing(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 4, 1, 16);
    opx_tilemap_at(&map, 1, 0)->height = 2;
    OPXParticles ps;
    opx_particles_create(&ps, 10);
    ps.map = &map;

    const OPXParticleStyle stays = {.life = {100, 100}, .gravity = 20, .lands = true};
    opx_particles_burst(&ps, &stays, vec3(8, 8, 5), 1);    // over the low tile
    opx_particles_burst(&ps, &stays, vec3(24, 8, 5), 1);   // over the raised one
    opx_particles_burst(&ps, &stays, vec3(-50, 8, 5), 1);  // off the map
    const OPXParticleStyle falls = {.life = {100, 100}, .gravity = 20};
    opx_particles_burst(&ps, &falls, vec3(8, 8, 5), 1);
    run(&ps, 3);
    CHECK(near(ps.items[0].position.z, 0));
    CHECK(near(ps.items[1].position.z, 2));
    CHECK(near(ps.items[2].position.z, 0));
    CHECK(ps.items[3].position.z < -10);

    opx_particles_clear(&ps);
    const OPXParticleStyle bounces = {.life = {100, 100}, .gravity = 20, .lands = true, .bounce = 0.5f};
    opx_particles_burst(&ps, &bounces, vec3(8, 8, 5), 1);
    float top = 0;
    bool landed = false;
    for (int i = 0; i < 120; i++) {
        opx_particles_update(&ps, 1.0f / 60.0f);
        CHECK(ps.items[0].position.z >= 0);
        if (ps.items[0].position.z <= 0) landed = true;
        if (landed) top = fmaxf(top, ps.items[0].position.z);
    }
    CHECK(top > 0.8f && top < 1.6f);   // half the speed is a quarter of the height

    opx_particles_destroy(&ps);
    opx_tilemap_destroy(&map);
}

static void test_drawing(void) {
    static OPXSpriteDraw queue[OPX_MAX_SPRITES];
    static OPXSpriteRenderer r;   // only the queue is used, so no GPU is needed
    r.drawQueue = queue;
    r.capacity = OPX_MAX_SPRITES;
    r.whiteTexture = (OPXTextureHandle){1};   // a texture as the GPU would have made it
    r.textures[1] = (OPXTexture){.used = true, .width = 1, .height = 1};
    OPXCamera cam = opx_camera_default();
    cam.viewW = 200; cam.viewH = 100; cam.zoom = 2;

    OPXParticles ps;
    opx_particles_create(&ps, 10);
    const OPXParticleStyle style = {.life = {1, 1}, .size = {4, 4}, .grow = 2, .from = {200, 100, 0, 255}, .to = {100, 200, 0, 55}, .glow = true};
    opx_particles_burst(&ps, &style, vec3(10, 0, 0), 1);
    opx_particles_update(&ps, 0.5f);
    opx_particles_draw(&ps, &r, &cam);
    CHECK(r.count == 1);
    CHECK(near(queue[0].pos.x, 120) && near(queue[0].pos.y, 50));
    CHECK(near(queue[0].size.x, 12));             // 4 pixels, halfway to twice that, at zoom 2
    CHECK(queue[0].color[0] == 150 && queue[0].color[1] == 150 && queue[0].color[3] == 155);
    CHECK(queue[0].glow && queue[0].layer == OPX_LAYER_OBJECTS);

    r.count = 0;
    opx_particles_clear(&ps);
    opx_particles_burst(&ps, &style, vec3(5000, 0, 0), 1);
    opx_particles_draw(&ps, &r, &cam);
    CHECK(r.count == 0);                          // out of view

    const OPXParticleStyle rain = {.life = {1, 1}, .size = {1, 1}, .grow = 1, .speed = {100, 100}, .angle = OPX_PI / 2, .streak = 0.1f};
    opx_particles_clear(&ps);
    opx_particles_burst(&ps, &rain, vec3(0, 0, 0), 1);
    opx_particles_draw(&ps, &r, &cam);
    CHECK(r.count == 1 && near(queue[0].size.x, 22) && near(queue[0].size.y, 2));   // 10 units of travel
    CHECK(near(queue[0].rotation, OPX_PI / 2));
    opx_particles_destroy(&ps);
}

int main(void) {
    test_burst_and_life();
    test_defaults();
    test_order_and_repeat();
    test_stream();
    test_landing();
    test_drawing();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
