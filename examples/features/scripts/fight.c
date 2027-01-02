#include "scripts/features.h"
#include <math.h>

// Page 11: a crowd after one hero. They see and hear, find their way with one flow field, keep
// apart, and only two strike at a time. The hero dashes with after-images and swings a blade with a
// trail, and a bite slows them for a while.

#define TILE 16.0f

static const OPXPixelArt HERO = {
    .colors = {{'h', 0x6B3FA0}, {'s', 0xF2C9A0}, {'b', 0x3D7DD8}, {'l', 0x23304D}},
    .rows = {"..hhhh..", ".hhhhhh.", ".hssssh.", "..ssss..", ".bbbbbb.", "sbbbbbbs", ".bbbbbb.", "..l..l..", "..l..l..",
             "..hhhh..", ".hhhhhh.", ".hssssh.", "..ssss..", ".bbbbbb.", "sbbbbbbs", ".bbbbbb.", ".l....l.", "l......l"},
    .frameH = 9, .fps = 8,
    .clips = {{"idle", 0, 1}, {"run", 0, 2}, {"swing", 0, 2}},
};
static const OPXArtState STATES[] = {
    {.name = "idle"}, {.name = "run"}, {.name = "swing", .once = true, .next = "idle"},
};
static const OPXArtChange CHANGES[] = {
    {.from = "idle", .to = "run"}, {.from = "run", .to = "idle"}, {.from = "idle", .to = "swing"}, {.from = "run", .to = "swing"},
};
static const OPXAttackTimes SWING = {.windup = 0.08f, .active = 0.16f, .recovery = 0.12f};
static const OPXAttackTimes BITE  = {.windup = 0.35f, .active = 0.10f, .recovery = 0.40f};
static const OPXSenses EYES = {.range = 150, .angle = OPX_PI * 0.8f, .close = 24, .walls = OPX_TILE_BLOCKED};

static void place_foe(Fight* f, Foe* foe) {
    OPXTileCoord t;
    do {
        t = (OPXTileCoord){opx_rand_int(1, f->map.width - 2), opx_rand_int(1, f->map.height - 2)};
        foe->at = opx_tilemap_tile_center(&f->map, t);
    } while (opx_tilemap_is_blocked(&f->map, t.x, t.y) || vec2_dist(foe->at, f->hero) < 90);
    foe->facing = opx_rand_direction();
    foe->health = 2;
    foe->memory = (OPXMemory){.forgetAfter = 4};
    foe->heard  = f->noises.made;
    opx_attack_cancel(&foe->bite);
}

bool fight_init(Fight* f, OpxiumEngine* engine) {
    if (!opx_tilemap_create(&f->map, 30, 17, TILE)) return false;
    opx_tilemap_outline_rect(&f->map, 0, 0, 30, 17, opx_tile(1, OPX_TILE_BLOCKED));
    opx_tilemap_fill_rect(&f->map, 8, 4, 1, 8, opx_tile(1, OPX_TILE_BLOCKED));
    opx_tilemap_fill_rect(&f->map, 20, 5, 1, 8, opx_tile(1, OPX_TILE_BLOCKED));
    opx_tilemap_fill_rect(&f->map, 12, 12, 5, 1, opx_tile(1, OPX_TILE_BLOCKED));
    f->hero   = vec2(15 * TILE, 8 * TILE);
    f->look   = vec2(1, 0);
    f->turns  = (OPXTokens){.most = 2};
    f->trail  = (OPXTrail){.seconds = 0.14f, .spacing = 2};
    f->ghosts = (OPXGhosts){.every = 0.03f, .seconds = 0.25f, .clear = 0.3f, .color = 0x66AAFF};
    f->player.art = opx_assets_pixels(engine, "fight hero", &HERO);
    f->states = opx_art_machine(STATES, 3, CHANGES, 4);
    opx_stat_set(&f->stats, "speed", 80);
    opx_stat_set(&f->stats, "max_health", 20);
    opx_stat_set(&f->stats, "health", 20);
    opx_stat_limit_by(&f->stats, "health", 0, "max_health");
    for (int i = 0; i < FIGHT_FOES; i++) place_foe(f, &f->foes[i]);
    return true;
}

void fight_shutdown(Fight* f) {
    opx_tilemap_destroy(&f->map);
    opx_flow_free(&f->flow);
    opx_stats_free(&f->stats);
}

static Vec2 blade_tip(const Fight* f) {
    const float part = opx_clamp01(f->swing.time / SWING.active);
    return vec2_add(vec2_add(f->hero, vec2(0, -5)), vec2_scale(vec2_from_angle(vec2_angle(f->look) + (part - 0.5f) * 2.6f), 24));
}

static void update_hero(Fight* f, OpxiumEngine* engine, float dt) {
    OPXInput* in = &engine->input;
    const Vec2 move = opx_axis2(in, "move_x", "move_y");
    if (vec2_len(move) > 0.1f) f->look = vec2_norm(move);

    if (opx_action_pressed(in, "jump")) {   // a dash, heard by everyone near
        f->dash = 0.16f;
        opx_sense_noise(&f->noises, f->hero, 130, 0);
    }
    f->dash -= dt;
    Vec2 step = vec2_scale(move, (float)opx_stat(&f->stats, "speed") * dt);
    if (f->dash > 0) step = vec2_scale(f->look, 330 * dt);
    f->hero = opx_tilemap_move_box(&f->map, f->hero, vec2(4, 3), step, 0, OPX_NO_STEP_LIMIT);

    // A press during a swing waits for its end
    if (opx_action_buffered(in, "throw", 0.2f) && !opx_attack_busy(&f->swing)) {
        opx_action_use(in, "throw");
        opx_attack_start(&f->swing, &SWING);
        opx_art_force(&f->states, &f->player, "swing");
        opx_art_stretch(&f->player, 0, 2, SWING.windup + SWING.active + SWING.recovery);
        opx_trail_break(&f->trail);
    }
    opx_attack_update(&f->swing, dt);
    if (f->swing.phase == OPX_ATTACK_ACTIVE) opx_trail_add(&f->trail, vec3(blade_tip(f).x, blade_tip(f).y, 0));
    opx_trail_update(&f->trail, dt);

    opx_art_ask(&f->states, &f->player, vec2_len(move) > 0.1f ? "run" : "idle");
    opx_art_machine_update(&f->states, &f->player, dt);
    opx_ghosts_update(&f->ghosts, f->dash > 0, &f->player, vec3(f->hero.x, f->hero.y + 4, 0), f->look.x < 0, dt);
}

static void update_foe(Fight* f, int i, const Vec2* places, float dt) {
    Foe* foe = &f->foes[i];
    const Vec2 middle = f->hero;
    opx_memory_update(&foe->memory, dt);
    OPXNoise heard;
    if (opx_sense_hears(&f->noises, foe->at, 1, foe->heard, &heard)) {
        foe->heard = heard.id;
        opx_memory_see(&foe->memory, heard.at);
    }
    if (opx_sense_sees(&EYES, &f->map, foe->at, foe->facing, middle)) opx_memory_see(&foe->memory, middle);

    const float distance = vec2_dist(foe->at, middle);
    OPXSteer steer = {0};
    if (foe->memory.known && !opx_attack_busy(&foe->bite)) {
        if (opx_tokens_take(&f->turns, i)) {
            opx_steer_add(&steer, opx_flow_direction(&f->flow, &f->map, foe->at), 1);
            if (distance < 14) opx_attack_start(&foe->bite, &BITE);
        } else if (distance < 90) {
            opx_steer_add(&steer, opx_steer_circle(foe->at, middle, 52, i % 2 ? 1 : -1), 0.8f);   // waits for its turn
        } else {
            opx_steer_add(&steer, opx_flow_direction(&f->flow, &f->map, foe->at), 1);
        }
    }
    if (!foe->memory.known) opx_tokens_give(&f->turns, i);
    opx_steer_add(&steer, opx_steer_apart(foe->at, places, FIGHT_FOES, 13), 1.2f);
    const Vec2 way = opx_steer_result(&steer);
    if (vec2_len(way) > 0.05f) foe->facing = way;
    foe->at = opx_tilemap_move_box(&f->map, foe->at, vec2(4, 3), vec2_scale(way, 46 * dt), 0, OPX_NO_STEP_LIMIT);

    opx_attack_update(&foe->bite, dt);
    if (foe->bite.phase == OPX_ATTACK_ACTIVE && distance < 20 && opx_attack_touch(&foe->bite, 0)) {
        opx_stat_change(&f->stats, "health", -1);
        opx_effect_add(&f->stats, &(OPXEffect){.source = "bitten", .stat = "speed", .percent = -50, .seconds = 1.5, .fades = true});
    }
    if (foe->bite.phase == OPX_ATTACK_RECOVERY && foe->bite.entered) opx_tokens_give(&f->turns, i);

    foe->hurt -= dt;
    if (f->swing.phase == OPX_ATTACK_ACTIVE && vec2_dist(foe->at, blade_tip(f)) < 15 && opx_attack_touch(&f->swing, i)) {
        foe->hurt = 0.35f;
        foe->at = opx_tilemap_move_box(&f->map, foe->at, vec2(4, 3), vec2_scale(vec2_dir(f->hero, foe->at), 8), 0, OPX_NO_STEP_LIMIT);
        if (--foe->health <= 0) {
            opx_tokens_give(&f->turns, i);
            f->felled++;
            place_foe(f, foe);
        }
    }
}

void fight_update(Fight* f, OpxiumEngine* engine, float dt) {
    OPXCamera* cam = &engine->camera;
    cam->projection = OPX_PROJ_FLAT;
    cam->position   = vec2(15 * TILE, 8.5f * TILE);
    cam->zoom       = fminf(cam->viewW / (31 * TILE), cam->viewH / (21 * TILE));
    f->time += dt;

    update_hero(f, engine, dt);
    const OPXTileCoord tile = opx_tilemap_world_to_tile(&f->map, f->hero);
    if (!f->flow.cost || tile.x != f->goal.x || tile.y != f->goal.y) {   // once for all of them, when it changes
        f->goal = tile;
        opx_flow_build(&f->flow, &f->map, &tile, 1, NULL);
    }
    Vec2 places[FIGHT_FOES];
    for (int i = 0; i < FIGHT_FOES; i++) places[i] = f->foes[i].at;
    for (int i = 0; i < FIGHT_FOES; i++) update_foe(f, i, places, dt);
    opx_sense_update(&f->noises, dt);
    opx_effects_update(&f->stats, 0, dt);
    if (opx_stat(&f->stats, "health") <= 0) { opx_stat_set(&f->stats, "health", 20); f->felled = 0; }
}

void fight_draw(Fight* f, OpxiumEngine* engine) {
    static const uint8_t WALL[3] = {66, 74, 104}, FLOOR[3] = {38, 43, 64};
    for (int y = 0; y < f->map.height; y++)
        for (int x = 0; x < f->map.width; x++)
            draw_world_rect(engine, (float)x * TILE, (float)y * TILE, TILE, TILE,
                            opx_tilemap_is_blocked(&f->map, x, y) ? WALL : FLOOR, OPX_LAYER_GROUND);

    // A spell circle on the ground, lightning of two kinds, and the five ways to draw over something
    const Vec3 circle = vec3(25 * TILE, 4.5f * TILE, 0);
    opx_draw_arc(engine, circle, 24, f->time, OPX_TAU, &(OPXStroke){.width = 2, .color = 0x66E0FF, .blend = OPX_BLEND_ADD, .ground = true});
    opx_draw_arc(engine, circle, 19, -f->time, 4.5f, &(OPXStroke){.width = 3, .color = 0x66E0FF, .fade = 1, .taper = 1, .blend = OPX_BLEND_ADD, .ground = true});
    opx_draw_bolt(engine, vec3(22.5f * TILE, 1.2f * TILE, 0), circle, &(OPXBolt){.branches = 3}, 1);
    opx_draw_bolt(engine, vec3(27.5f * TILE, 1.2f * TILE, 0), circle,
                  &(OPXBolt){.branches = 2, .color = 0x100018, .edgeColor = 0x909090, .blend = OPX_BLEND_SUBTRACT}, 2);
    static const uint8_t LIGHT[3] = {190, 170, 90};
    draw_world_rect(engine, 1.5f * TILE, 13.2f * TILE, 6 * TILE, TILE, LIGHT, OPX_LAYER_GROUND);
    for (int i = 0; i < OPX_BLEND_COUNT; i++) {
        const Vec2 at = opx_world_to_screen(engine, vec3((2.0f + (float)i * 1.2f) * TILE, 13.7f * TILE, 0));
        OPXSpriteDraw s = opx_sprite(engine->sprites.whiteTexture, at.x, at.y);
        s.size = vec2(0.8f * TILE * engine->camera.zoom, 1.8f * TILE * engine->camera.zoom);
        s.color[0] = 90; s.color[1] = 130; s.color[2] = 200; s.color[3] = 200;
        s.blend = (OPXBlend)i;
        opx_sprite_draw(&engine->sprites, &s);
    }

    for (int i = 0; i < FIGHT_FOES; i++) {
        const Foe* foe = &f->foes[i];
        const bool bites = foe->bite.phase == OPX_ATTACK_ACTIVE;
        const uint32_t color = foe->hurt > 0 ? 0xFFFFFF : opx_tokens_has(&f->turns, i) ? 0xE85D4A : foe->memory.known ? 0xD9A441 : 0x6B7A99;
        const float size = bites ? 13.0f : 10.0f;
        opx_draw_box(engine, opx_rect_centered(foe->at, vec2(size, size)), color, 1, OPX_LAYER_OBJECTS);
        const Vec2 eye = vec2_add(foe->at, vec2_scale(vec2_norm(foe->facing), 4));
        opx_draw_box(engine, opx_rect_centered(eye, vec2(3, 3)), 0x101018, 1, OPX_LAYER_OVERLAY);
    }
    opx_ghosts_draw(engine, &f->ghosts);
    opx_art_draw(engine, &f->player, vec3(f->hero.x, f->hero.y + 4, 0), f->look.x < 0);
    opx_trail_draw(engine, &f->trail, &(OPXStroke){.width = 7, .taper = 1, .fade = 1, .color = 0xE8F8FF, .colorEnd = 0x4488FF, .blend = OPX_BLEND_ADD});
}
