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

static void test_walls(void) {
    OPXTile tiles[16] = {0};
    OPXTilemap map = {0};
    map.width = map.height = 4;
    map.tileSize = 10;
    map.tiles = tiles;
    for (int y = 0; y < 4; y++) tiles[y * 4 + 2].flags = OPX_TILE_BLOCKED;   // a wall from x = 20
    OPXParticles ps;
    CHECK(opx_particles_create(&ps, 100));
    ps.map = &map;
    OPXParticleStyle ball = {.life = {10, 10}, .hits = true, .bounce = 0.5f};
    CHECK(opx_particles_throw(&ps, &ball, vec3(15, 15, 0), vec3(40, 0, 0)));
    for (int i = 0; i < 10; i++) opx_particles_update(&ps, 0.05f);
    CHECK(ps.items[0].velocity.x == -20.0f && ps.items[0].position.x < 20.0f);

    opx_particles_clear(&ps);
    ball.hits = false;
    opx_particles_throw(&ps, &ball, vec3(15, 15, 0), vec3(40, 0, 0));
    for (int i = 0; i < 10; i++) opx_particles_update(&ps, 0.05f);
    CHECK(ps.items[0].position.x > 30.0f);                       // nothing stops this one

    // One that ends at the wall throws others from there
    static const OPXParticleStyle bits = {.life = {1, 1}};
    opx_particles_clear(&ps);
    ball.hits = ball.dies = true;
    ball.then = &bits;
    ball.thenCount = 5;
    opx_particles_throw(&ps, &ball, vec3(15, 15, 0), vec3(40, 0, 0));
    for (int i = 0; i < 4; i++) opx_particles_update(&ps, 0.05f);
    CHECK(ps.count == 5 && ps.items[0].position.x < 20.0f && ps.items[0].style.then == NULL);
    for (int i = 0; i < 25; i++) opx_particles_update(&ps, 0.05f);
    CHECK(ps.count == 0);

    // A hundred that end at once: as many as there is room for
    ball.life = (OPXRange){0.1f, 0.1f};
    opx_particles_burst(&ps, &ball, vec3(5, 5, 0), 100);
    opx_particles_update(&ps, 0.2f);
    CHECK(ps.count == 100);
    opx_particles_destroy(&ps);
}

static void test_pull(void) {
    OPXParticles ps;
    CHECK(opx_particles_create(&ps, 10));
    const OPXParticleStyle coin = {.life = {10, 10}, .pulled = 1}, stone = {.life = {10, 10}};
    opx_particles_throw(&ps, &coin, vec3(0, 0, 0), vec3(0, 0, 0));
    opx_particles_throw(&ps, &stone, vec3(0, 0, 0), vec3(0, 0, 0));
    opx_particles_throw(&ps, &coin, vec3(-200, 0, 0), vec3(0, 0, 0));
    opx_particles_pull(&ps, vec3(50, 0, 0), 100, 100);
    opx_particles_update(&ps, 0.1f);
    CHECK(ps.items[0].velocity.x > 4.0f && ps.items[1].velocity.x == 0.0f && ps.items[2].velocity.x == 0.0f);
    const float before = ps.items[0].velocity.x;
    opx_particles_update(&ps, 0.1f);                             // it counts for one update
    CHECK(ps.items[0].velocity.x == before);
    opx_particles_destroy(&ps);
}

static void test_style_text(void) {
    OPXParticleStyle s;
    CHECK(opx_particle_style_parse(&s, "{\"life\": [0.2, 0.5], \"speed\": 40, \"spread\": 360, \"lands\": true, \"bounce\": 0.4,"
                                       "\"from\": \"#FFF0A0\", \"to\": \"#FF5A1400\", \"push\": [1, 2], \"area\": [3, 4], \"wrong\": 1}", NULL));
    CHECK(s.life.min == 0.2f && s.life.max == 0.5f && s.speed.min == 40 && s.speed.max == 40);
    CHECK(fabsf(s.spread - 2 * OPX_PI) < 1e-4f && s.lands && s.bounce == 0.4f && !s.glow);
    CHECK(s.from[0] == 255 && s.from[1] == 240 && s.from[3] == 255 && s.to[2] == 20 && s.to[3] == 0);
    CHECK(s.push.x == 1 && s.push.y == 2 && s.area.x == 3 && s.area.y == 4 && s.area.z == 0);
    CHECK(!opx_particle_style_parse(&s, "{ not json", NULL) && s.bounce == 0.4f);   // the old one stays
}

static void test_weather(OPXProjection projection) {
    static OpxiumEngine engine;
    engine.camera.projection = projection;
    engine.camera.viewW = 800;
    engine.camera.viewH = 600;
    engine.camera.zoom  = 2;
    engine.camera.heightScale = 8;
    OPXWeather w;
    CHECK(opx_weather_create(&w));
    opx_weather_update(&w, &engine, 0.1f);
    CHECK(w.drops.count == 0);
    w.rain = 1;
    w.change = 1;
    w.wind = vec2(50, 0);
    for (int i = 0; i < 120; i++) opx_weather_update(&w, &engine, 1 / 60.0f);
    CHECK(w.now.rain == 1 && w.now.wind.x > 40 && w.drops.count > 200 && w.drops.count < w.drops.capacity);
    int seen = 0;
    for (int i = 0; i < w.drops.count; i++) {
        const Vec2 at = opx_camera_world_to_screen(&engine.camera, w.drops.items[i].position);
        seen += at.x > 0 && at.x < 800 && at.y > 0 && at.y < 600;
    }
    CHECK(seen > w.drops.count / 4);   // where one looks; the rest is on its way in from above or beside it
    w.rain = 0;
    for (int i = 0; i < 180; i++) opx_weather_update(&w, &engine, 1 / 60.0f);
    CHECK(w.drops.count == 0);
    opx_weather_destroy(&w);
}

int main(void) {
    test_burst_and_life();
    test_defaults();
    test_order_and_repeat();
    test_stream();
    test_landing();
    test_drawing();
    test_walls();
    test_pull();
    test_style_text();
    test_weather(OPX_PROJ_FLAT);
    test_weather(OPX_PROJ_TOPDOWN_25D);

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
