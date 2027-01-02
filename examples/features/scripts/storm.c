#include "scripts/features.h"
#include <math.h>

// Page 13: two players on one screen, each half with a camera of its own; weather that comes and goes;
// lamps whose light stays at the foot of a cliff; trees that fade when they cover someone; things
// dragged between two bags; and words with a style.

enum { GRASS, ROCK };
#define TILE 16.0f

static const OPXPixelArt TILES = {
    .colors = {{'g', 0x4E8F52}, {'G', 0x5E9F58}, {'r', 0x8A8478}, {'R', 0xA09A8C}},
    .rows = {"gggggggg", "ggGggggg", "gggggggg", "gggggGgg", "gggggggg", "gGgggggg", "gggggggg", "ggggggGg",
             "RRRRRRRR", "Rrrrrrrr", "Rrrrrrrr", "RrrRrrrr", "Rrrrrrrr", "RrrrrRrr", "Rrrrrrrr", "Rrrrrrrr"},
    .frameH = 8,
};
static const OPXPixelArt TREE = {
    .colors = {{'l', 0x2F6B3A}, {'L', 0x458A4C}, {'t', 0x6B4A30}},
    .rows = {"....llll....", "..llLLllll..", ".llLLllllll.", ".lLLllllLll.", "llLlllllLLll", "lllllllllLll", "llllLllllll.", ".llLLlllll..",
             "..llllllll..", "....llll....", ".....tt.....", ".....tt.....", ".....tt.....", "....tttt...."},
};
static const OPXPixelArt PERSON = {
    .colors = {{'h', 0x5A3A22}, {'s', 0xF2C9A0}, {'b', 0xFFFFFF}, {'l', 0x3A3A55}},
    .rows = {"..hhhh..", ".hhhhhh.", ".hssssh.", "..ssss..", ".bbbbbb.", "sbbbbbbs", ".bbbbbb.", ".bbbbbb.", "..l..l..", "..l..l.."},
};
static const char* const ITEMS =
    "{\"lantern\": {\"name\": \"Lantern\", \"w\": 1, \"h\": 2}, \"rope\": {\"name\": \"Rope\", \"w\": 2, \"h\": 1},"
    " \"bread\": {\"name\": \"Bread\", \"stack\": 5}, \"axe\": {\"name\": \"Axe\", \"w\": 2, \"h\": 2}}";

bool storm_init(Storm* s, OpxiumEngine* engine) {
    if (!opx_tilemap_create(&s->map, 40, 26, TILE) || !opx_weather_create(&s->weather)) return false;
    opx_tilemap_fill(&s->map, opx_tile(GRASS, 0));
    opx_tilemap_fill_rect(&s->map, 14, 6, 12, 5, (OPXTile){ROCK, 3, OPX_TILE_BLOCKED});
    opx_tilemap_fill_rect(&s->map, 4, 15, 5, 3, (OPXTile){ROCK, 2, OPX_TILE_BLOCKED});
    OPXArt* tiles = opx_assets_pixels(engine, "storm tiles", &TILES);
    opx_assets_as_tiles(engine, tiles);
    s->tiles  = (OPXTileset){.texture = tiles->texture, .sheet = tiles->sheet};
    s->tree   = opx_assets_pixels(engine, "storm tree", &TREE);
    s->person = opx_assets_pixels(engine, "storm person", &PERSON);
    s->who[0] = vec2(13 * TILE, 13 * TILE);
    s->who[1] = vec2(27 * TILE, 14 * TILE);
    s->weather.change = 2;
    opx_items_parse(&s->items, ITEMS);
    s->pack  = opx_bag_make_grid(&s->items, 4, 3);
    s->chest = opx_bag_make_grid(&s->items, 4, 3);
    opx_bag_add(&s->pack, "lantern", 1);
    opx_bag_add(&s->pack, "bread", 7);
    opx_bag_add(&s->chest, "axe", 1);
    opx_bag_add(&s->chest, "rope", 1);
    return true;
}

void storm_shutdown(Storm* s) {
    opx_tilemap_destroy(&s->map);
    opx_weather_destroy(&s->weather);
    opx_bag_free(&s->pack);
    opx_bag_free(&s->chest);
    opx_items_free(&s->items);
}

void storm_update(Storm* s, OpxiumEngine* engine, float dt) {
    if (engine->viewCount != 2) {
        OPXCamera* cam = &engine->camera;
        cam->projection  = OPX_PROJ_TOPDOWN_25D;
        cam->tileSize    = TILE;
        cam->heightScale = 8;
        cam->ground      = NULL;
        cam->zoom        = 3;
        opx_split_screen(engine, 2);
        for (int i = 0; i < 2; i++) engine->views[i].camera.position = s->who[i];
    }
    s->time += dt;
    // Rain, then snow, then it clears
    const float hour = fmodf(s->time, 36);
    s->weather.rain = hour < 14 ? 0.8f : 0;
    s->weather.snow = hour >= 14 && hour < 26 ? 0.8f : 0;
    s->weather.fog  = hour < 26 ? 0.35f : 0;
    s->weather.wind = vec2(hour < 14 ? 50.0f : 15.0f, 0);
    if (hour < 14 && opx_rand_chance(dt * 0.15f)) opx_weather_lightning(&s->weather);
    opx_weather_update(&s->weather, engine, dt);

    // The second player goes by itself here; a game gives each an OPXInput, see opx_input_update_device
    const Vec2 go[2] = {vec2_norm(opx_axis2(&engine->input, "move_x", "move_y")), vec2(cosf(s->time * 0.4f), sinf(s->time * 0.55f))};
    for (int i = 0; i < 2; i++) {
        s->who[i] = opx_tilemap_move_box(&s->map, s->who[i], vec2(5, 4), vec2_scale(go[i], (i ? 30.0f : 80.0f) * dt), 0, OPX_NO_STEP_LIMIT);
        opx_camera_follow(&engine->views[i].camera, s->who[i], dt, 6);
    }
}

static void stand(const Storm* s, OpxiumEngine* engine, OPXArt* art, Vec2 feet, uint32_t tint, bool fades) {
    (void)s;
    const Vec3 at = vec3(feet.x, feet.y, 0);
    const Vec2 on = opx_world_to_screen(engine, at);
    OPXSpriteDraw d = opx_sprite_frame(art->texture, &art->sheet, 0, roundf(on.x), roundf(on.y), engine->camera.zoom * (fades ? 2 : 1));
    d.origin = vec2(0.5f, 1);
    d.layer  = OPX_LAYER_OBJECTS;
    d.depth  = opx_camera_depth(&engine->camera, at);
    for (int i = 0; i < 3; i++) d.color[i] = (uint8_t)(tint >> (16 - i * 8));
    if (fades) opx_see_through(engine, &d, at);
    opx_sprite_draw(&engine->sprites, &d);
}

// Called once for each half, with engine->camera set to that one's
void storm_draw(Storm* s, OpxiumEngine* engine) {
    static const float TREES[][2] = {{10, 14}, {12.5f, 16}, {29, 16}, {31, 12}, {24, 15}, {6, 8}, {33, 19}, {18, 18}};
    opx_tilemap_draw(&engine->sprites, &s->map, &s->tiles, &engine->camera, NULL);
    for (int i = 0; i < 2; i++) opx_scene_keep_in_sight(engine, vec3(s->who[i].x, s->who[i].y - 4, 0));
    for (int i = 0; i < 2; i++) {
        opx_draw_shadow(engine, vec3(s->who[i].x, s->who[i].y, 0), 12, 0.4f);
        stand(s, engine, s->person, s->who[i], i ? 0x80B0FF : 0xFF9080, false);
    }
    for (size_t i = 0; i < sizeof(TREES) / sizeof(TREES[0]); i++) stand(s, engine, s->tree, vec2(TREES[i][0] * TILE, TREES[i][1] * TILE), 0xFFFFFF, true);

    opx_ambient(engine, 0x484C78);
    opx_light_walls(engine, &s->map, 0);
    opx_light_heights(engine, true);   // the rocks are higher than the lamps
    for (int i = 0; i < 2; i++) opx_light(engine, vec3(s->who[i].x, s->who[i].y, 0), 110, i ? 0xA0C8FF : 0xFFC890, 1);
    opx_weather_draw(&s->weather, engine);
}

void storm_ui(Storm* s, OpxiumEngine* engine) {
    (void)engine;
    OPX_UI_SCREEN_PANEL(OPX_UI_BOTTOM) {
        opx_ui_rich("Drag things between the [accent]pack[/] and the [#FFC890]chest[/]. The [wave]weather[/] [big]changes[/].");
        OPX_UI_ROW() {
            opx_ui_bag(&s->hand, "pack", &s->pack, 0);
            opx_ui_space(12);
            opx_ui_bag(&s->hand, "chest", &s->chest, 0);
        }
    }
    if (opx_ui_bag_hand(&s->hand)) opx_ui_toast("Here a game could drop it on the ground");
}
