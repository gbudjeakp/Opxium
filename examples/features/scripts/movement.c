#include "scripts/features.h"
#include <math.h>
#include <string.h>

#define TILE 16.0f
#define RUN_SPEED (8.0f * TILE)

//  # solid   = one-way platform   / \ slopes   aA Bb gentle slopes up and down   H ladder
static const char* const LEVEL[] = {
    "#..............................................#",
    "#..............................................#",
    "#..............................................#",
    "#....=====H====................................#",
    "#.........H....................................#",
    "#.........H....................................#",
    "#.........H......................aA#\\..........#",
    "#.........H....................aA####\\.........#",
    "#.........H...../\\...........aA#######Bb.......#",
    "#.........H..../##\\........./###########Bb.....#",
    "#.........H.../####\\........##############.....#",
    "#.........H../######\\..........................#",
    "#####################.....................######",
    "#####################.....................######",
    "################################################",
};
#define LEVEL_H ((int)(sizeof(LEVEL) / sizeof(LEVEL[0])))

bool movement_init(Movement* m) {
    if (!opx_tilemap_create(&m->map, (int)strlen(LEVEL[0]), LEVEL_H, TILE)) return false;
    for (int y = 0; y < LEVEL_H; y++) {
        for (int x = 0; x < m->map.width; x++) {
            uint8_t flags = 0;
            switch (LEVEL[y][x]) {
                case '#':  flags = OPX_TILE_BLOCKED; break;
                case '=':  flags = OPX_TILE_ONEWAY; break;
                case 'a':  flags = OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_LOW; break;
                case 'A':  flags = OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_HIGH; break;
                case 'B':  flags = OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_HIGH; break;
                case 'b':  flags = OPX_TILE_SLOPE_DOWN | OPX_TILE_SLOPE_LOW; break;
                case '/':  flags = OPX_TILE_SLOPE_UP; break;
                case '\\': flags = OPX_TILE_SLOPE_DOWN; break;
                case 'H':  flags = OPX_TILE_LADDER; break;
                default: break;
            }
            opx_tilemap_at(&m->map, x, y)->flags = flags;
        }
    }
    m->hero = opx_platformer_make(vec2(5 * TILE, 11 * TILE), vec2(5, 7));
    // One goes side to side over the pit, one up to the long ledge
    m->lifts[0] = opx_moving_platform_make(vec2(23 * TILE, 12 * TILE), vec2(39 * TILE, 12 * TILE), vec2(24, 3), 60);
    m->lifts[1] = opx_moving_platform_make(vec2(27 * TILE, 12 * TILE), vec2(27 * TILE, 5 * TILE), vec2(20, 3), 45);
    for (int i = 0; i < CRATE_COUNT; i++) m->crates[i] = vec2((24.0f + 5.0f * (float)i) * TILE, 14 * TILE - 7);
    return true;
}

void movement_update(Movement* m, OpxiumEngine* engine) {
    const OPXInput* in = &engine->input;
    if (opx_action_pressed(in, "jump")) m->jumpPressed = true;
    if (opx_action_released(in, "jump")) m->jumpReleased = true;
    if (opx_action_pressed(in, "down")) m->dropPressed = true;

    OPXCamera* cam = &engine->camera;
    float levelW = (float)m->map.width * TILE, levelH = (float)m->map.height * TILE;
    cam->projection = OPX_PROJ_FLAT;
    cam->zoom = fmaxf(2.0f, cam->viewH / levelH);   // a taller window shows the level bigger
    opx_camera_follow(cam, m->hero.position, engine->deltaTime, 8.0f);
    opx_camera_clamp(cam, vec2(0, 0), vec2(levelW, levelH));
}

void movement_fixed_update(Movement* m, OpxiumEngine* engine, float dt) {
    OPXPlatformConfig physics = opx_platformer_default_config(TILE);
    OPXPlatformBody* hero = &m->hero;

    // The stick moves the hero at any speed; keys are all or nothing
    hero->velocity.x = opx_axis(&engine->input, "move_x") * RUN_SPEED;
    hero->climb      = opx_axis(&engine->input, "move_y");
    if (m->jumpPressed)  opx_platformer_press_jump(hero, &physics);
    if (m->jumpReleased) opx_platformer_release_jump(hero, &physics);
    if (m->dropPressed)  opx_platformer_drop_down(hero);
    m->jumpPressed = m->jumpReleased = m->dropPressed = false;

    for (int i = 0; i < LIFT_COUNT; i++) opx_moving_platform_step(&m->lifts[i], dt);
    opx_platformer_step_on(&m->map, hero, &physics, m->lifts, LIFT_COUNT, dt);

    // Pushing crates: whatever overlaps the hero is moved out of the way, if there is room
    OPXShape2D crate = opx_shape_box(vec2(7, 7)), heroShape = opx_shape_box(hero->halfExtents);
    for (int i = 0; i < CRATE_COUNT; i++) {
        OPXContact2D hit;
        if (!opx_shapes_contact(crate, m->crates[i], heroShape, hero->position, &hit) || hit.normal.x == 0.0f) continue;
        Vec2 push = vec2(hit.normal.x * hit.depth, 0);
        m->crates[i] = opx_tilemap_move_box(&m->map, m->crates[i], crate.halfExtents, push, 0, OPX_NO_STEP_LIMIT);
    }
    m->laserAngle += dt * 0.6f;
}

static void draw_tile(const Movement* m, OpxiumEngine* engine, int x, int y) {
    static const uint8_t ground[3] = {72, 86, 122}, grass[3] = {112, 190, 120}, wood[3] = {186, 140, 92}, rung[3] = {214, 176, 112};
    uint8_t flags = opx_tilemap_at(&m->map, x, y)->flags;
    float px = (float)x * TILE, py = (float)y * TILE, left, right;

    if (flags & OPX_TILE_BLOCKED) {
        draw_world_rect(engine, px, py, TILE, TILE, ground, OPX_LAYER_GROUND);
        const OPXTile* above = opx_tilemap_at(&m->map, x, y - 1);
        if (above && !(above->flags & (OPX_TILE_BLOCKED | OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_DOWN)))
            draw_world_rect(engine, px, py, TILE, 3, grass, OPX_LAYER_OBJECTS);
    } else if (opx_tile_slope(flags, &left, &right)) {
        for (int i = 0; i < (int)TILE; i++) {   // one thin column for each step of the ramp
            float top = TILE * (1 - left - (right - left) * ((float)i + 0.5f) / TILE);
            draw_world_rect(engine, px + (float)i, py + top, 1, TILE - top, ground, OPX_LAYER_GROUND);
            draw_world_rect(engine, px + (float)i, py + top, 1, 3, grass, OPX_LAYER_OBJECTS);
        }
    } else if (flags & OPX_TILE_ONEWAY) {
        draw_world_rect(engine, px, py, TILE, 4, wood, OPX_LAYER_GROUND);
    } else if (flags & OPX_TILE_LADDER) {
        draw_world_rect(engine, px + 2, py, 2, TILE, rung, OPX_LAYER_GROUND);
        draw_world_rect(engine, px + 12, py, 2, TILE, rung, OPX_LAYER_GROUND);
        for (int i = 1; i < (int)TILE; i += 5) draw_world_rect(engine, px + 2, py + (float)i, 12, 2, rung, OPX_LAYER_GROUND);
    }
}

void movement_draw(Movement* m, OpxiumEngine* engine) {
    static const uint8_t lift[3] = {120, 170, 250}, crate[3] = {206, 150, 84}, body[3] = {250, 220, 110};
    static const uint8_t climbing[3] = {250, 160, 110}, lamp[3] = {230, 80, 90}, beam[3] = {200, 70, 90}, spark[3] = {255, 200, 200};

    int x0, y0, x1, y1;
    opx_tilemap_visible_range(&m->map, &engine->camera, &x0, &y0, &x1, &y1);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) draw_tile(m, engine, x, y);

    for (int i = 0; i < LIFT_COUNT; i++) {
        const OPXMovingPlatform* p = &m->lifts[i];
        draw_world_rect(engine, p->position.x - p->halfExtents.x, p->position.y - p->halfExtents.y,
                        p->halfExtents.x * 2, p->halfExtents.y * 2, lift, OPX_LAYER_OBJECTS);
    }
    for (int i = 0; i < CRATE_COUNT; i++)
        draw_world_rect(engine, m->crates[i].x - 7, m->crates[i].y - 7, 14, 14, crate, OPX_LAYER_OBJECTS);
    const OPXPlatformBody* h = &m->hero;
    draw_world_rect(engine, h->position.x - h->halfExtents.x, h->position.y - h->halfExtents.y, h->halfExtents.x * 2,
                    h->halfExtents.y * 2, h->climbing ? climbing : body, OPX_LAYER_OBJECTS);

    // A turning laser: it stops at the first solid tile, or at the hero if that is nearer
    Vec2 from = vec2(24 * TILE, 4 * TILE);
    Vec2 to = vec2_add(from, vec2(cosf(m->laserAngle) * 600, sinf(m->laserAngle) * 600));
    OPXRayHit hit;
    if (opx_tilemap_raycast(&m->map, from, to, OPX_TILE_BLOCKED | OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_DOWN, &hit))
        to = vec2(hit.point.x, hit.point.y);
    float t;
    bool hitHero = opx_shape_raycast(opx_shape_box(h->halfExtents), h->position, from, to, &t);
    if (hitHero) to = vec2_add(from, vec2_scale(vec2_sub(to, from), t));
    draw_world_line(engine, from, to, hitHero ? spark : beam);
    draw_world_rect(engine, from.x - 3, from.y - 3, 6, 6, lamp, OPX_LAYER_OVERLAY);
    draw_world_rect(engine, to.x - 2, to.y - 2, 4, 4, spark, OPX_LAYER_OVERLAY);
}
