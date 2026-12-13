#include "scripts/features.h"
#include <math.h>
#include <string.h>

#define TILE 16.0f
#define WALK_SPEED (5.0f * TILE)
#define JUMP_HEIGHT 1.3f

// A digit is the height of the ground, ~ is water and H is a ladder: raised ground you can climb
static const char* const MAP[] = {
    "~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
    "~000000000~~~~~~~~~000000~~~",
    "~0033333000~~~~~~~00000000~~",
    "~0033333000~~~~~~~00222200~~",
    "~0033H33000~~~~~~~00222200~~",
    "~0000000000~~~~~~~0022H200~~",
    "~0000000000~~~~~~~00000000~~",
    "~0011100000~~~~~~~00000010~~",
    "~0011100000~~~~~~~00000010~~",
    "~000000000~~~~~~~~0000000~~~",
    "~~~~~~~~~~~~~~~~~~~~~~~~~~~~",
};
#define MAP_H ((int)(sizeof(MAP) / sizeof(MAP[0])))

bool heights_init(Heights* h, OpxiumEngine* engine) {
    if (!opx_tilemap_create(&h->map, (int)strlen(MAP[0]), MAP_H, TILE)) return false;
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < h->map.width; x++) {
            OPXTile* t = opx_tilemap_at(&h->map, x, y);
            char c = MAP[y][x];
            if (c == '~') t->flags = OPX_TILE_BLOCKED;
            else if (c == 'H') { t->flags = OPX_TILE_LADDER; t->height = opx_tilemap_at(&h->map, x - 1, y)->height; }
            else t->height = (uint8_t)(c - '0');
        }
    }
    h->hero = opx_body25_make(vec2(5.5f * TILE, 6.2f * TILE), 0, vec2(5, 4));
    // From shore to shore, and beside the cliff from the ground to its top
    h->platforms[0] = opx_moving_platform25_make(vec3(12.5f * TILE, 6 * TILE, 0), vec3(16.5f * TILE, 6 * TILE, 0), vec2(1.5f * TILE, 14), 3);
    h->platforms[1] = opx_moving_platform25_make(vec3(8.6f * TILE, 3 * TILE, 0), vec3(8.6f * TILE, 3 * TILE, 3), vec2(9, 10), 2);
    h->thud = opx_sound_create_tone(engine->audio, 110.0f, 0.12f);
    return true;
}

void heights_update(Heights* h, OpxiumEngine* engine) {
    if (opx_action_pressed(&engine->input, "jump")) h->jumpPressed = true;

    OPXCamera* cam = &engine->camera;
    float width = (float)h->map.width * TILE, height = (float)h->map.height * TILE;
    cam->projection  = OPX_PROJ_TOPDOWN_25D;
    cam->heightScale = 12;
    cam->zoom = fmaxf(2.0f, fmaxf(cam->viewW / width, cam->viewH / height));   // always fill the window
    opx_camera_follow(cam, h->hero.position, engine->deltaTime, 8.0f);
    opx_camera_clamp(cam, vec2(0, 0), vec2(width, height));
}

void heights_fixed_update(Heights* h, OpxiumEngine* engine, float dt) {
    OPXBody25Config physics = opx_body25_default_config();
    OPXBody25* hero = &h->hero;
    Vec2 way = vec2(opx_axis(&engine->input, "move_x"), opx_axis(&engine->input, "move_y"));
    if (vec2_len(way) > 1.0f) way = vec2_norm(way);
    hero->velocity = vec2_scale(way, WALK_SPEED);
    if (h->jumpPressed) opx_body25_jump(hero, &physics, JUMP_HEIGHT);
    h->jumpPressed = false;

    for (int i = 0; i < 2; i++) opx_moving_platform25_step(&h->platforms[i], dt);
    opx_body25_step_on(&h->map, hero, &physics, h->platforms, 2, dt);
    if (hero->justLanded) opx_sound_play_at(engine->audio, h->thud, vec3(hero->position.x, hero->position.y, hero->z));
}

// ── Drawing ───────────────────────────────────────────────────────────────────

// A block standing on the ground: its top at height z, and its front side down to `bottom`
static void draw_block(OpxiumEngine* engine, float x, float y, float w, float d, float z, float bottom,
                       const uint8_t top[3], const uint8_t front[3], int layer, float depth) {
    const OPXCamera* cam = &engine->camera;
    Vec2 a = opx_camera_world_to_screen(cam, vec3(x, y, z)), b = opx_camera_world_to_screen(cam, vec3(x + w, y + d, z));
    Vec2 foot = opx_camera_world_to_screen(cam, vec3(x, y + d, bottom));
    float x0 = roundf(a.x), x1 = roundf(b.x), y0 = roundf(a.y), y1 = roundf(b.y), y2 = roundf(foot.y);
    opx_sprites_rect(&engine->sprites, x0, y0, x1 - x0, y1 - y0, top[0], top[1], top[2], 255, layer, depth);
    if (y2 > y1) opx_sprites_rect(&engine->sprites, x0, y1, x1 - x0, y2 - y1, front[0], front[1], front[2], 255, layer, depth);
}

static float depth_at(OpxiumEngine* engine, float y, float z) { return opx_camera_depth(&engine->camera, vec3(0, y, z)); }

void heights_draw(Heights* h, OpxiumEngine* engine) {
    static const uint8_t water[3] = {48, 104, 176}, grass[4][3] = {{110, 176, 96}, {124, 190, 106}, {138, 202, 116}, {154, 214, 128}};
    static const uint8_t cliff[3] = {116, 96, 84}, rung[3] = {224, 186, 120}, wood[3] = {190, 142, 92}, side[3] = {128, 92, 60};
    static const uint8_t iron[3] = {150, 170, 200}, ironSide[3] = {96, 110, 136};
    static const uint8_t body[3] = {250, 220, 110}, climbing[3] = {250, 160, 110}, shade[3] = {30, 40, 50};

    // Everything goes into one layer, sorted by how near its front edge is
    for (int y = 0; y < h->map.height; y++) {
        for (int x = 0; x < h->map.width; x++) {
            const OPXTile* t = opx_tilemap_at(&h->map, x, y);
            float px = (float)x * TILE, py = (float)y * TILE;
            if (t->flags & OPX_TILE_BLOCKED) {
                draw_world_rect(engine, px, py, TILE, TILE, water, OPX_LAYER_GROUND);
                continue;
            }
            float z = (float)t->height, front = depth_at(engine, py, z);
            draw_block(engine, px, py, TILE, TILE, z, 0, grass[t->height % 4], cliff, OPX_LAYER_OBJECTS, front);
            for (int i = 0; (t->flags & OPX_TILE_LADDER) && i < 3 * t->height; i++) {
                float at = z - 0.25f - (float)i / 3.0f;
                draw_block(engine, px + 3, py + TILE, TILE - 6, 0, at, at - 0.15f, rung, rung, OPX_LAYER_OBJECTS, front + 0.01f);
            }
        }
    }
    const OPXMovingPlatform25* f = &h->platforms[0];
    const OPXMovingPlatform25* l = &h->platforms[1];
    draw_block(engine, f->position.x - f->halfExtents.x, f->position.y - f->halfExtents.y, f->halfExtents.x * 2, f->halfExtents.y * 2,
               f->z, f->z - 0.4f, wood, side, OPX_LAYER_OBJECTS, depth_at(engine, f->position.y - f->halfExtents.y, f->z) + 0.02f);
    draw_block(engine, l->position.x - l->halfExtents.x, l->position.y - l->halfExtents.y, l->halfExtents.x * 2, l->halfExtents.y * 2,
               l->z, l->z - 0.3f, iron, ironSide, OPX_LAYER_OBJECTS, depth_at(engine, l->position.y, l->z) + 0.02f);

    const OPXBody25* b = &h->hero;
    float ground = b->platform ? b->platform->z : opx_body25_ground_height(&h->map, b);
    float near = depth_at(engine, b->position.y + b->halfExtents.y, b->z) + 0.03f;
    if (!b->climbing)
        draw_block(engine, b->position.x - 5, b->position.y - 3, 10, 6, ground, ground, shade, shade, OPX_LAYER_OBJECTS, near - 0.01f);
    draw_block(engine, b->position.x - 5, b->position.y - 2, 10, 4, b->z + 1.1f, b->z, b->climbing ? climbing : body,
               b->climbing ? climbing : body, OPX_LAYER_OBJECTS, near);
}
