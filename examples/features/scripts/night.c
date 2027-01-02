#include "scripts/features.h"
#include <math.h>
#include <stdio.h>

// Page 12: an isometric courtyard at night. Lamps whose light the walls stop, a map with heights that
// hide who is behind them, a tile picked with the mouse, words that float up, and a shockwave that
// bends the finished picture.

enum { GRASS, STONE, WATER };
#define TILE 32.0f

static const OPXPixelArt TILES = {
    .colors = {{'g', 0x4E8F52}, {'G', 0x6BAA5A}, {'s', 0x9AA0B4}, {'S', 0x7E849A}, {'w', 0x3A78B8}, {'W', 0x86C4EA}},
    .rows = {"..............gggg..............",
             "............gGGggggg............",
             "..........gggggggggGgg..........",
             "........gGgggggggggggGgg........",
             "......gggggggggggggggggggg......",
             "....gggggGggGggggggGgGgggggg....",
             "..gGgGggggGggggggggggggggggggg..",
             "gGggGggGggggggGGgggggggggggggGgg",
             "gggggggGgggggggggggggggggggggggg",
             "..ggggggggGggggggggggggggGgggG..",
             "....ggggggGggggggggggggggggg....",
             "......gggggGggGggggggGGggG......",
             "........ggGggggggggggggg........",
             "..........Gggggggggggg..........",
             "............ggggggGg............",
             "..............gggg..............",
             "..............ssss..............",
             "............ssssssss............",
             "..........ssSssSSSssSs..........",
             "........sssssssSssssssSs........",
             "......ssssssssssssSsssssss......",
             "....ssssssSsssssssssssssssss....",
             "..sssSssssssssssssssssssssssss..",
             "sssssssssssssssSSsssssSsssssssss",
             "sssssSssssssssssssssssssssssssss",
             "..ssssssssssSssssssssSssssssss..",
             "....ssssSssssssssssssssssssS....",
             "......ssssssssssssssSsssss......",
             "........ssSsssssssssSssS........",
             "..........ssssssssssss..........",
             "............sssssssS............",
             "..............Ssss..............",
             "..............wwww..............",
             "............wwwwwwww............",
             "..........wwwwwwwwWWww..........",
             "........wwwwwwwwWWwwwwww........",
             "......wwwwwwwwWWwwwwwwwwwW......",
             "....wwwwwwwwWWwwwwwwwwwWWwww....",
             "..wwwwwwwwWWwwwwwwwwwWWwwwwwww..",
             "wwwwwwwwWWwwwwwwwwwWWwwwwwwwwwWW",
             "wwwwwwWWwwwwwwwwwWWwwwwwwwwwWWww",
             "..wwWWwwwwwwwwwWWwwwwwwwwwWWww..",
             "....wwwwwwwwwWWwwwwwwwwwWWww....",
             "......wwwwwWWwwwwwwwwwWWww......",
             "........wWWwwwwwwwwwWWww........",
             "..........wwwwwwwwWWww..........",
             "............wwwwWWww............",
             "..............WWww..............",
             "..............wwwW..............",
             "............wwwWWwww............",
             "..........wwwWWwwwwwww..........",
             "........wwwWWwwwwwwwwwWW........",
             "......wwwWWwwwwwwwwwWWwwww......",
             "....wwwWWwwwwwwwwwWWwwwwwwww....",
             "..wwwWWwwwwwwwwwWWwwwwwwwwwWWw..",
             "wwwWWwwwwwwwwwWWwwwwwwwwwWWwwwww",
             "wWWwwwwwwwwwWWwwwwwwwwwWWwwwwwww",
             "..wwwwwwwwWWwwwwwwwwwWWwwwwwww..",
             "....wwwwWWwwwwwwwwwWWwwwwwww....",
             "......WWwwwwwwwwwWWwwwwwww......",
             "........wwwwwwwWWwwwwwww........",
             "..........wwwWWwwwwwww..........",
             "............Wwwwwwww............",
             "..............wwww.............."},
    .frameH = 16,
};
static const OPXPixelArt HERO = {
    .colors = {{'h', 0xC0392B}, {'s', 0xF2C9A0}, {'b', 0xE8E8F0}, {'l', 0x3A3A55}},
    .rows = {"..hhhh..", ".hhhhhh.", ".hssssh.", "..ssss..", ".bbbbbb.", "sbbbbbbs", ".bbbbbb.", ".bbbbbb.", "..l..l..", "..l..l.."},
};
// Letters are heights; '~' is water
static const char* const COURT[] = {
    "................", ".3333333..1111..", ".3.....3..1221..", ".3.....3..1221..", ".3........1111..", ".3.....3........",
    ".333.333....~~~.", "............~~~.", "...2....2...~~~.", "................", "...2....2...33..", "............3...",
    ".~~.........3...", ".~~~...333333...", "..~~............", "................"};

bool night_init(Night* n, OpxiumEngine* engine) {
    if (!opx_tilemap_create(&n->map, 16, 16, TILE)) return false;
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            const char c = COURT[y][x];
            OPXTile t = opx_tile(c == '~' ? WATER : c == '.' ? GRASS : STONE, c == '.' ? 0 : OPX_TILE_BLOCKED);
            if (c == '~') t.flags = OPX_TILE_HAZARD;   // stops nobody's light
            t.height = (uint8_t)(c >= '1' && c <= '9' ? c - '0' : 0);
            opx_tilemap_set(&n->map, x, y, t);
        }
    OPXArt* tiles = opx_assets_pixels(engine, "night tiles", &TILES);
    opx_assets_as_tiles(engine, tiles);
    n->tiles = (OPXTileset){.texture = tiles->texture, .sheet = tiles->sheet, .effectCount = 1};
    n->tiles.effects[0] = (OPXTileEffect){.id = WATER, .frames = 2, .fps = 2};
    n->heroArt   = opx_assets_pixels(engine, "night hero", &HERO);
    n->shockwave = opx_assets_shader(engine, "shockwave.frag");
    n->hero      = vec2(5.5f * TILE, 7.5f * TILE);
    n->age       = 10;
    n->reach     = 150;
    n->night     = 0.25f;
    opx_tune(engine, "night/lamp reach", &n->reach, 20, 300);
    opx_tune(engine, "night/light left", &n->night, 0, 1);
    return true;
}

void night_shutdown(Night* n) { opx_tilemap_destroy(&n->map); }

void night_update(Night* n, OpxiumEngine* engine, float dt) {
    OPXCamera* cam = &engine->camera;
    cam->projection  = OPX_PROJ_ISO;
    cam->tileSize    = TILE;
    cam->isoTileW    = 32;
    cam->isoTileH    = 16;
    cam->heightScale = 8;
    cam->ground      = &n->map;
    cam->zoom        = fminf(cam->viewW / 440, cam->viewH / 300);
    cam->position    = vec2_lerp(cam->position, n->hero, opx_clamp01(dt * 6));

    const Vec2 way = opx_camera_turn(cam, opx_axis2(&engine->input, "move_x", "move_y"));
    n->hero = opx_tilemap_move_box(&n->map, n->hero, vec2(6, 6), vec2_scale(way, 110 * dt), 0, OPX_NO_STEP_LIMIT);
    n->time += dt;
    n->age += dt;
    if (!opx_tilemap_pick(&n->map, cam, engine->input.mouse, &n->picked)) n->picked = (OPXTileCoord){-1, -1};
    if (opx_action_pressed(&engine->input, "throw") && opx_tilemap_in_bounds(&n->map, n->picked.x, n->picked.y)) {
        const int h = opx_tilemap_at(&n->map, n->picked.x, n->picked.y)->height;
        const Vec2 middle = opx_tilemap_tile_center(&n->map, n->picked);
        char words[24];
        snprintf(words, sizeof(words), "height %d", h);
        opx_popup(engine, vec3(middle.x, middle.y, (float)h), words, &(OPXPopupStyle){.color = 0xFFE9A0});
    }
    if (opx_action_pressed(&engine->input, "jump")) { n->age = 0; n->burst = n->hero; }
}

void night_draw(Night* n, OpxiumEngine* engine) {
    const Vec3 hero = vec3(n->hero.x, n->hero.y, 0);
    const OPXCamera* cam = &engine->camera;
    OPXTileDrawOptions look = opx_tile_draw_options();
    look.raisedLayer = OPX_LAYER_OBJECTS;
    look.seen = &hero;
    look.seenCount = 1;
    opx_tilemap_draw(&engine->sprites, &n->map, &n->tiles, cam, &look);

    opx_draw_shadow(engine, hero, 14, 0.5f);
    const Vec2 at = opx_world_to_screen(engine, hero);
    OPXSpriteDraw s = opx_sprite_frame(n->heroArt->texture, &n->heroArt->sheet, 0, roundf(at.x), roundf(at.y), cam->zoom);
    s.origin = vec2(0.5f, 1);
    s.layer  = OPX_LAYER_OBJECTS;
    s.depth  = opx_camera_depth(cam, hero);
    opx_sprite_outline(&engine->sprites, &s, 0xFFE9A0, 2);
    opx_sprite_draw(&engine->sprites, &s);

    const uint8_t left = (uint8_t)(n->night * 255);
    opx_ambient(engine, (uint32_t)(left * 3 / 4) << 16 | (uint32_t)(left * 4 / 5) << 8 | left);
    opx_light_walls(engine, &n->map, OPX_TILE_BLOCKED);
    opx_light(engine, hero, n->reach, 0xFFD9A0, 1);
    opx_light(engine, vec3(4.5f * TILE, 3.5f * TILE, 0), 120 + 6 * sinf(n->time * 9), 0xFF7030, 1);
    opx_light(engine, vec3(9.0f * TILE, 11.5f * TILE, 0), 130, 0x50A0FF, 1);

    if (n->age < 0.9f) {
        const Vec2 b = opx_world_to_screen(engine, vec3(n->burst.x, n->burst.y, 0));
        opx_screen_effect(engine, n->shockwave, (float[4]){b.x / cam->viewW, b.y / cam->viewH, n->age / 0.9f, cam->viewW / cam->viewH});
    }
    if (opx_tilemap_in_bounds(&n->map, n->picked.x, n->picked.y)) {
        const OPXRect r = opx_tilemap_tile_rect(&n->map, n->picked);
        const float z = opx_tilemap_at(&n->map, n->picked.x, n->picked.y)->height;
        const Vec3 ring[4] = {vec3(r.x, r.y, z), vec3(r.x + r.w, r.y, z), vec3(r.x + r.w, r.y + r.h, z), vec3(r.x, r.y + r.h, z)};
        opx_draw_path(engine, ring, 4, &(OPXStroke){.width = 1, .color = 0xFFFFFF, .closed = true});
    }
}
