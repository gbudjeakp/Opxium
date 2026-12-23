// A stress test: a 1024 x 1024 2.5D map with hills and cliffs, and 100 000 things moving across
// it, with the camera flying over. It prints where the time of a frame goes, so a change to the
// engine can be measured. Run it with `make bench` from the engine folder.
//
//   BENCH_SPRITES=200000 make bench      how many things move
//   BENCH_ZOOM=0.5 make bench            further out: many more tiles on the screen at once
//   OPXIUM_BENCH_FRAMES=600 make bench   stop after that many frames and print the averages
#include "opxium/opxium.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define MAP_SIZE 1024
#define TILE     16.0f

typedef struct {
    OPXTilemap       map;
    OPXTileset       tiles;
    OPXTextureHandle dot;
    Vec2*            position;
    Vec2*            velocity;
    int              count;
    float            time;
    int              frames, limit;
    OPXFrameStats    total;          // added up, for the averages
    int              totalFrames;
} Bench;

static OPXTextureHandle make_texture(OpxiumEngine* engine, int w, int h, uint32_t (*color)(int x, int y)) {
    unsigned char* rgba = malloc((size_t)w * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t c = color(x, y);
            unsigned char* p = &rgba[(y * w + x) * 4];
            p[0] = (unsigned char)(c >> 24); p[1] = (unsigned char)(c >> 16); p[2] = (unsigned char)(c >> 8); p[3] = (unsigned char)c;
        }
    OPXTextureHandle t = opx_texture_create(&engine->sprites, w, h, rgba);
    free(rgba);
    return t;
}

// Four 16 x 16 tiles side by side: water, sand, grass, rock
static uint32_t tile_pixel(int x, int y) {
    static const uint32_t base[4] = {0x2F6FB0FF, 0xD9C27AFF, 0x5FA84BFF, 0x8A8F98FF};
    uint32_t c = base[x / 16];
    return ((x * 7 + y * 13) % 9 == 0) ? (c & 0xF0F0F0FF) : c;
}

static uint32_t dot_pixel(int x, int y) {
    float dx = (float)x - 3.5f, dy = (float)y - 3.5f;
    return dx * dx + dy * dy <= 12.5f ? 0xFFFFFFFF : 0;
}

static bool start(Bench* b, OpxiumEngine* engine) {
    if (!opx_tilemap_create(&b->map, MAP_SIZE, MAP_SIZE, TILE)) return false;
    for (int y = 0; y < MAP_SIZE; y++)
        for (int x = 0; x < MAP_SIZE; x++) {
            float n = opx_noise_detailed((float)x, (float)y, 7, 4, 0.02f);
            int id = n < 0.35f ? 0 : n < 0.42f ? 1 : n < 0.7f ? 2 : 3;
            OPXTile* t = opx_tilemap_at(&b->map, x, y);
            t->id = (uint16_t)id;
            t->height = (uint8_t)(id == 0 ? 0 : (int)((n - 0.35f) * 10.0f));
        }
    b->tiles.texture = make_texture(engine, 64, 16, tile_pixel);
    b->tiles.sheet = opx_sheet_make(64, 16, 16, 16, 0);
    b->dot = make_texture(engine, 8, 8, dot_pixel);

    const char* want = getenv("BENCH_SPRITES");
    b->count = want ? atoi(want) : 100000;
    if (b->count < 0) b->count = 0;
    const char* frames = getenv("OPXIUM_BENCH_FRAMES");
    b->limit = frames ? atoi(frames) : 0;
    b->position = malloc(sizeof(Vec2) * (size_t)(b->count ? b->count : 1));
    b->velocity = malloc(sizeof(Vec2) * (size_t)(b->count ? b->count : 1));
    if (!b->position || !b->velocity) return false;
    OPXRandom rng = opx_random_make(1);
    OPXRect world = opx_tilemap_bounds(&b->map);
    for (int i = 0; i < b->count; i++) {
        b->position[i] = opx_random_in_rect(&rng, world);
        b->velocity[i] = vec2_scale(opx_random_direction(&rng), opx_random_float(&rng, 10, 60));
    }

    OPXCamera* cam = &engine->camera;
    cam->projection = OPX_PROJ_TOPDOWN_25D;
    const char* zoom = getenv("BENCH_ZOOM");
    cam->zoom = zoom && atof(zoom) > 0 ? (float)atof(zoom) : 2.0f;
    cam->heightScale = 6;
    opxium_engine_set_clear_color(engine, 16, 20, 32);
    printf("[bench] %d things on a %d x %d map\n", b->count, MAP_SIZE, MAP_SIZE);
    return true;
}

static void add(OPXFrameStats* to, const OPXFrameStats* s) {
    to->frame += s->frame; to->busy += s->busy; to->update += s->update; to->fixed += s->fixed;
    to->draw += s->draw; to->ui += s->ui; to->record += s->record; to->wait += s->wait;
    to->sprites += s->sprites; to->spritesCulled += s->spritesCulled; to->drawCalls += s->drawCalls;
}

static void report(const char* what, const OPXFrameStats* t, int n) {
    if (n <= 0) return;
    float k = 1.0f / (float)n;
    printf("[bench] %s over %d frames: %.1f fps | busy %.2f ms (update %.2f, fixed %.2f, draw %.2f, ui %.2f, record %.2f) | "
           "%u sprites drawn, %u off screen, %u draw calls\n",
           what, n, t->frame > 0 ? 1000.0f / (t->frame * k) : 0.0f, t->busy * k, t->update * k, t->fixed * k, t->draw * k,
           t->ui * k, t->record * k, (unsigned)(t->sprites / (uint32_t)n), (unsigned)(t->spritesCulled / (uint32_t)n),
           (unsigned)(t->drawCalls / (uint32_t)n));
}

static void update(OpxiumEngine* engine, float dt, void* userData) {
    Bench* b = userData;
    if (opx_action_pressed(&engine->input, "quit")) opxium_engine_request_quit(engine);
    b->time += dt;

    // Everything moves every frame, and turns back at the edge of the map
    float edge = (float)MAP_SIZE * TILE;
    for (int i = 0; i < b->count; i++) {
        Vec2* p = &b->position[i];
        Vec2* v = &b->velocity[i];
        *p = vec2_add(*p, vec2_scale(*v, dt));
        if (p->x < 0 || p->x > edge) v->x = -v->x;
        if (p->y < 0 || p->y > edge) v->y = -v->y;
    }
    float r = 2000.0f;
    engine->camera.position = vec2(edge * 0.5f + cosf(b->time * 0.2f) * r, edge * 0.5f + sinf(b->time * 0.2f) * r);

    // The first frames load and warm up; they are not counted
    b->frames++;
    if (b->frames > 30) {
        add(&b->total, &engine->stats);
        b->totalFrames++;
        if (b->totalFrames % 240 == 0) report("running", &b->total, b->totalFrames);
    }
    if (b->limit > 0 && b->frames >= b->limit + 30) opxium_engine_request_quit(engine);
}

static void draw(OpxiumEngine* engine, float dt, void* userData) {
    (void)dt;
    Bench* b = userData;
    opx_tilemap_draw(&engine->sprites, &b->map, &b->tiles, &engine->camera, NULL);
    const OPXCamera* cam = &engine->camera;
    for (int i = 0; i < b->count; i++) {
        Vec3 at = vec3(b->position[i].x, b->position[i].y, 0);
        Vec2 s = opx_camera_world_to_screen(cam, at);
        OPXSpriteDraw d = opx_sprite(b->dot, s.x, s.y);
        d.depth = opx_camera_depth(cam, at);
        d.color[0] = (uint8_t)(128 + (i * 37) % 128);
        d.color[2] = (uint8_t)(128 + (i * 91) % 128);
        opx_sprite_draw(&engine->sprites, &d);
    }
}

static void ui(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    (void)input; (void)dt;
    Bench* b = userData;
    const OPXFrameStats* s = &engine->stats;
    OPX_UI_SCREEN_PANEL(OPX_UI_TOP_LEFT) {
        opx_ui_title("%.0f fps", s->frame > 0 ? 1000.0 / s->frame : 0.0);
        opx_ui_text("Busy %.2f ms of %.2f", (double)s->busy, (double)s->frame);
        opx_ui_small("update %.2f  draw %.2f  ui %.2f  record %.2f", (double)s->update, (double)s->draw, (double)s->ui,
                     (double)s->record);
        opx_ui_small("%d things, %u sprites drawn, %u off screen, %u draw calls", b->count, s->sprites, s->spritesCulled,
                     s->drawCalls);
    }
}

int main(void) {
    OpxiumConfig config = opxium_default_config();
    config.projectRoot = ".";
    OpxiumEngine* engine = calloc(1, sizeof(*engine));
    static Bench bench;
    if (!engine || opxium_engine_init(engine, &config) != OPXIUM_SUCCESS) return EXIT_FAILURE;
    if (!start(&bench, engine)) {
        fprintf(stderr, "Out of memory\n");
        opxium_engine_shutdown(engine);
        return EXIT_FAILURE;
    }
    opxium_engine_set_update_callback(engine, update, &bench);
    opxium_engine_set_draw_callback(engine, draw, &bench);
    opxium_engine_set_ui_callback(engine, ui, &bench);
    opxium_engine_run(engine);
    report("finished", &bench.total, bench.totalFrames);
    opxium_engine_shutdown(engine);
    opx_tilemap_destroy(&bench.map);
    free(bench.position);
    free(bench.velocity);
    free(engine);
    return EXIT_SUCCESS;
}
