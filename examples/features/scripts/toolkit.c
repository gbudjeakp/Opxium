#include "scripts/features.h"
#include <math.h>
#include <string.h>

// Page 8: the toolkit. A level built in code with the tile tools and autotiled, a hero that runs
// with a little weight, a bounce pad, balls that bounce off the walls, a shaking camera and a seed
// that makes a new level.

#define TILE     8.0f
#define MAP_W    64
#define MAP_H    26
#define TERRAIN  100   // what the level is drawn with, before autotiling picks the pieces
#define PAD      3     // the bounce pad's tile

// The tiles: a 3x3 block of ground (corners, edges, middle) and a pad, made pixel by pixel
static void make_tiles(Toolkit* t, OpxiumEngine* engine) {
    enum { W = 4 * 8, H = 3 * 8 };
    static unsigned char rgba[W * H * 4];
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int col = x / 8, row = y / 8, px = x % 8, py = y % 8;
            uint32_t c = ((px * 7 + py * 13) % 5 == 0) ? 0x5A3A2A : 0x7A4E38;   // dirt with specks
            if (col < 3) {
                if (row == 0 && py < 3) c = py == 0 ? 0x8EDB6A : 0x5FA84B;      // grass along the top
                if ((col == 0 && px == 0) || (col == 2 && px == 7) || (row == 2 && py == 7)) c = 0x3C261C;
                if (row == 0 && py < 3 && ((col == 0 && px == 0) || (col == 2 && px == 7))) c = 0x4B8A3A;
            } else if (row == 0) {   // the pad: a spring under a red top
                c = py < 3 ? (py == 0 ? 0xFF7B6B : 0xE5484D) : (px % 3 == 0 ? 0xD8DEE9 : 0x00000000);
            } else {
                c = 0;
            }
            unsigned char* p = &rgba[(y * W + x) * 4];
            p[0] = (unsigned char)(c >> 16); p[1] = (unsigned char)(c >> 8); p[2] = (unsigned char)c;
            p[3] = c ? 255 : 0;
        }
    t->tiles.texture = opx_texture_create(&engine->sprites, W, H, rgba);
    t->tiles.sheet = opx_sheet_make(W, H, 8, 8, 0);
}

// Builds the level from the seed: ground, hills, floating ledges and a pad
static void build(Toolkit* t) {
    OPXTilemap* map = &t->map;
    OPXRandom rng = opx_random_make(t->seed);
    OPXTile ground = opx_tile(TERRAIN, OPX_TILE_BLOCKED);

    opx_tilemap_fill(map, opx_tile(OPX_TILE_NONE, 0));
    opx_tilemap_fill_rect(map, 0, MAP_H - 3, MAP_W, 3, ground);                    // the floor
    opx_tilemap_fill_rect(map, 0, 0, 1, MAP_H, ground);                            // walls at the ends
    opx_tilemap_fill_rect(map, MAP_W - 1, 0, 1, MAP_H, ground);
    for (int i = 0; i < 3; i++)                                                     // hills
        opx_tilemap_fill_circle(map, opx_random_int(&rng, 8, MAP_W - 8), MAP_H - 3, opx_random_float(&rng, 2.5f, 5), ground);
    for (int i = 0; i < 7; i++) {                                                   // ledges
        int w = opx_random_int(&rng, 3, 7), x = opx_random_int(&rng, 3, MAP_W - 3 - w), y = opx_random_int(&rng, 6, MAP_H - 9);
        opx_tilemap_fill_rect(map, x, y, w, opx_random_int(&rng, 1, 2), ground);
    }
    OPXAutotile rule = opx_autotile_3x3(TERRAIN, 0, 4);
    rule.edgesMatch = true;   // no edge drawn along the border of the map
    opx_tilemap_autotile(map, &rule);

    // The pad stands on the floor, somewhere without a hill
    int padX = 6;
    for (int x = 6; x < MAP_W - 6; x++)
        if (opx_tilemap_at(map, x, MAP_H - 4)->id == OPX_TILE_NONE && opx_tilemap_at(map, x + 1, MAP_H - 4)->id == OPX_TILE_NONE) {
            padX = x;
            if (opx_random_chance(&rng, 0.15f)) break;
        }
    opx_tilemap_set(map, padX, MAP_H - 4, opx_tile(PAD, OPX_TILE_BLOCKED));
    t->pad = opx_area_rect(opx_rect((float)padX * TILE, (float)(MAP_H - 4) * TILE - 2, TILE, 3));

    t->hero = opx_platformer_make(vec2(3 * TILE, (MAP_H - 6) * TILE), vec2(3, 5));
    t->ballCount = 0;
}

bool toolkit_init(Toolkit* t, OpxiumEngine* engine) {
    if (!opx_tilemap_create(&t->map, MAP_W, MAP_H, TILE)) return false;
    make_tiles(t, engine);
    t->seed = 7;
    t->squash = opx_spring(1, 4, 0.25f);
    build(t);
    return true;
}

void toolkit_update(Toolkit* t, OpxiumEngine* engine) {
    const OPXInput* in = &engine->input;
    if (opx_action_pressed(in, "jump"))     t->jumpPressed = true;
    if (opx_action_released(in, "jump"))    t->jumpReleased = true;
    if (opx_action_pressed(in, "regenerate")) {
        t->seed = (uint32_t)opx_rand_int(1, 1 << 30);
        build(t);
        opx_ui_toast("A new level from seed %u", t->seed);
    }

    // Throw a ball at the mouse
    if (opx_action_pressed(in, "throw") && !opx_ui_wants_mouse()) {
        Vec2 from = vec2_sub(t->hero.position, vec2(0, 4));
        Vec2 way = vec2_dir(from, opx_mouse_world(engine));
        OPXProjectile ball = opx_projectile_ball(from, vec2_scale(way, 260), 2, 420, 0.65f);
        ball.lifetime = 8;
        t->balls[t->ballCount % TOOLKIT_BALLS] = ball;
        t->ballCount++;
    }

    OPXCamera* cam = &engine->camera;
    cam->projection = OPX_PROJ_FLAT;
    cam->zoom = fmaxf(2.0f, cam->viewH / ((float)MAP_H * TILE));
    opx_camera_track_in(engine, t->hero.position, opx_tilemap_bounds(&t->map), engine->deltaTime);
    opx_spring_update(&t->squash, engine->deltaTime);
}

void toolkit_fixed_update(Toolkit* t, OpxiumEngine* engine, float dt) {
    const OPXInput* in = &engine->input;
    OPXPlatformConfig cfg = opx_platformer_default_config(TILE);
    float run = opx_axis(in, "move_x");
    opx_platformer_run(&t->hero, run, 90, t->hero.grounded ? 900 : 500, dt);   // less grip in the air
    if (t->jumpPressed)  opx_platformer_press_jump(&t->hero, &cfg);
    if (t->jumpReleased) opx_platformer_release_jump(&t->hero, &cfg);
    t->jumpPressed = t->jumpReleased = false;
    opx_platformer_step(&t->map, &t->hero, &cfg, dt);
    if (run != 0) t->facingLeft = run < 0;

    // The pad throws whoever lands on it high up
    OPXShape2D feet = opx_shape_box(t->hero.halfExtents);
    opx_area_update(&t->pad, feet, t->hero.position, dt);
    if (t->pad.inside && t->hero.velocity.y >= 0) {
        opx_platformer_bounce(&t->hero, &cfg, 15 * TILE);
        opx_camera_shake(engine, 0.35f);
        t->squash.value = 0.4f;   // squashed flat; the spring brings it back
        t->bounces++;
    }

    int count = t->ballCount < TOOLKIT_BALLS ? t->ballCount : TOOLKIT_BALLS;
    for (int i = 0; i < count; i++) {
        OPXProjectile* b = &t->balls[i];
        bool wasAlive = b->alive;
        opx_projectile_step(&t->map, b, dt);
        if (wasAlive && b->hit && fabsf(b->velocity.y) > 120) opx_camera_shake(engine, 0.08f);
    }
}

void toolkit_draw(Toolkit* t, OpxiumEngine* engine) {
    opx_tilemap_draw(&engine->sprites, &t->map, &t->tiles, &engine->camera, NULL);

    // The pad's spring, squashed and stretched; the tile itself is its top
    OPXRect pad = opx_rect_centered(t->pad.position, vec2_scale(t->pad.shape.halfExtents, 2));
    float h = 4 * opx_clamp(t->squash.value, 0.2f, 2.0f);
    opx_draw_box(engine, opx_rect(pad.x + 1, pad.y - h, pad.w - 2, h), 0xFFB4A8, 0.9f, OPX_LAYER_OBJECTS);

    for (int i = 0; i < (t->ballCount < TOOLKIT_BALLS ? t->ballCount : TOOLKIT_BALLS); i++) {
        const OPXProjectile* b = &t->balls[i];
        if (b->alive) opx_draw_box(engine, opx_rect_centered(b->position, vec2(4, 4)), b->resting ? 0x9AA3B8 : 0xFFD166, 1, OPX_LAYER_OBJECTS);
    }

    // The hero, and an outline of the pad's area
    const OPXPlatformBody* hero = &t->hero;
    OPXRect body = opx_rect_centered(hero->position, vec2_scale(hero->halfExtents, 2));
    opx_draw_box(engine, body, 0x5EC8F2, 1, OPX_LAYER_OBJECTS);
    Vec2 eye = vec2(hero->position.x + (t->facingLeft ? -1.5f : 1.5f), hero->position.y - 2);
    opx_draw_box(engine, opx_rect_centered(eye, vec2(1.5f, 1.5f)), 0x0B1020, 1, OPX_LAYER_OVERLAY);
    opx_draw_outline(engine, pad, 0xFFD166, 1, OPX_LAYER_OVERLAY);

    // A line from the hero to where a ball would go
    if (!opx_ui_wants_mouse()) opx_draw_line(engine, hero->position, opx_mouse_world(engine), 0xFFFFFF, 1, OPX_LAYER_OVERLAY);
}
