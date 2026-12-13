// A whole game in one file: run, jump, collect the coins, reach the door.
//
//     make tiny                          run it (from the engine folder)
//     make project my-game FROM=tiny     make your own copy
//     make live                          ...and run that: every time you save, it starts again
//
// The levels and the pictures are text, so this file is all there is to change. Start by putting
// another 'o' in a level.

#include "opxium/opxium.h"
#include <clay.h>
#include <math.h>
#include <stdio.h>

// ── Pictures: one character is one pixel, '.' is see-through ──────────────────

static const OPXPixelArt TILES = {   // the first 8 rows are tile 0, the next 8 tile 1, ...
    .frameH = 8,
    .rows = {
        "dddddddd",   // 0: dirt
        "dddDdddd",
        "dddddddd",
        "dddddDdd",
        "dDdddddd",
        "dddddddd",
        "ddddddDd",
        "ddDddddd",

        "gGgggGgg",   // 1: grass
        "gggggggg",
        "gdgggdgg",
        "dddgdddg",
        "dddddddd",
        "dDddddDd",
        "dddddddd",
        "dddDdddd",

        "wwwwwwww",   // 2: plank
        "wWWwwWWw",
        "dddddddd",
        "........",
        "........",
        "........",
        "........",
        "........",

        "........",   // 3: spikes
        "........",
        "...s....",
        "...s...s",
        "s.sSs..s",
        "s.sSs.sS",
        "SsSSSsSS",
        "SSSSSSSS",

        "bbbbbbbb",   // 4: water
        "bbbbbbbb",
        "bbbbbbbb",
        "bbbbbbbb",
        "bbbbbbbb",
        "bbbbbbbb",
        "bbbbbbbb",
        "bbbbbbbb",
    },
    .colors = {{'d', 0x7A4E38}, {'D', 0x633B2B}, {'g', 0x5FA84B}, {'G', 0x7CC75F}, {'w', 0xB98A55},
               {'W', 0xD3A56B}, {'s', 0xDDE4EE}, {'S', 0x9AA7BC}, {'b', 0x2F7FB8}},
};

static const OPXPixelArt HERO = {
    .frameH = 8,
    .fps    = 8,
    .rows = {
        "..rrrr..",   // 0: standing
        ".rrrrrr.",
        ".ssksks.",
        ".ssssss.",
        "..bbbb..",
        ".sbbbbs.",
        "..bbbb..",
        "..k..k..",

        "..rrrr..",   // 1: blinking
        ".rrrrrr.",
        ".ssssss.",
        ".ssssss.",
        "..bbbb..",
        ".sbbbbs.",
        "..bbbb..",
        "..k..k..",

        "..rrrr..",   // 2: a step
        ".rrrrrr.",
        ".ssksks.",
        ".ssssss.",
        "..bbbbs.",
        ".sbbbb..",
        "..bbbbk.",
        ".k......",

        "..rrrr..",   // 3: the other step
        ".rrrrrr.",
        ".ssksks.",
        ".ssssss.",
        ".sbbbb..",
        "..bbbbs.",
        "..bbbb..",
        "...kk...",

        "..rrrr..",   // 4: in the air
        ".rrrrrr.",
        ".ssksks.",
        "sssssss.",
        "..bbbb.s",
        "..bbbb..",
        ".kbbbbk.",
        "........",
    },
    .colors = {{'r', 0xC8413B}, {'s', 0xF2C49B}, {'k', 0x2A2433}, {'b', 0x3F6FB5}},
    .clips  = {{"idle", 0, 1}, {"run", 2, 2}, {"air", 4, 1}},
};

static const OPXPixelArt COIN = {
    .frameH = 6,
    .fps    = 7,
    .rows = {
        ".yyyy.", "yYYyyo", "yYyyyo", "yYyyyo", "yyyyyo", ".oooo.",
        "..yy..", ".yYyo.", ".yYyo.", ".yYyo.", ".yyyo.", "..oo..",
        "..yy..", "..yo..", "..yo..", "..yo..", "..yo..", "..oo..",
        "..yy..", ".yYyo.", ".yYyo.", ".yYyo.", ".yyyo.", "..oo..",
    },
    .colors = {{'y', 0xF5C542}, {'Y', 0xFFF1A8}, {'o', 0xB97F1E}},
};

static const OPXPixelArt DOOR = {
    .rows = {
        ".wwwwww.", "wddddddw", "wdDDDDdw", "wdDDDDdw", "wdDDDDdw", "wdDDDDdw",
        "wddddddw", "wddddydw", "wddddddw", "wdDDDDdw", "wdDDDDdw", "wddddddw",
    },
    .colors = {{'w', 0xC9A06A}, {'d', 0x6B4A2F}, {'D', 0x543820}, {'y', 0xF5C542}},
};

// ── What the game remembers ───────────────────────────────────────────────────

#define MAX_COINS 64

typedef struct {
    OPXArt *heroArt, *coinArt, *doorArt;
    OPXShaderHandle glow;

    OPXPlatformBody hero;
    OPXArtPlayer    heroAnim, coinAnim, doorAnim;
    Vec2  start;
    bool  facingLeft;
    float flash;                 // seconds of glowing left after a coin
    bool  jumpPressed, jumpReleased;

    Vec2  coins[MAX_COINS];
    bool  taken[MAX_COINS];
    int   coinCount, collected;
    Vec2  door;
} Game;

// Runs when a level starts, before anything in it appears
static void clear_level(OPXScene* scene, void* userData) {
    (void)scene;
    Game* game = userData;
    game->coinCount = game->collected = 0;
}

// ── Levels ────────────────────────────────────────────────────────────────────

#define LEGEND {                                                                  \
    {'#', .tile = 0, .top = 1, .flags = OPX_TILE_BLOCKED},   /* grass on top */   \
    {'=', .tile = 2, .flags = OPX_TILE_ONEWAY},              /* jump through */   \
    {'^', .tile = 3, .flags = OPX_TILE_HAZARD},                                   \
    {'~', .tile = 4, .flags = OPX_TILE_HAZARD, .shader = "water.frag"},           \
    {'P', .spawn = "player"},                                                     \
    {'o', .spawn = "coin"},                                                       \
    {'D', .spawn = "door"},                                                       \
}

static const OPXLevel MEADOW = {
    .mode       = OPX_SCENE_SIDEVIEW_2D,
    .pixels     = &TILES,
    .zoom       = 5,
    .background = {140, 200, 232},
    .legend     = LEGEND,
    .build      = clear_level,
    .rows = {
        "........................................",
        "........................................",
        "........................................",
        "........................................",
        "........................................",
        "............o..o........................",
        "...........======.........oo............",
        "........................======..........",
        ".......oo...............................",
        "......====..........o................D..",
        "...................###....^^........####",
        "..P...............#####..####.....######",
        "########..####~~~~#####..####~~~~~######",
        "########..####~~~~#####..####~~~~~######",
        "########..####~~~~#####..####~~~~~######",
    },
};

static const OPXLevel CAVE = {
    .mode       = OPX_SCENE_SIDEVIEW_2D,
    .pixels     = &TILES,
    .zoom       = 5,
    .background = {38, 34, 56},
    .legend     = LEGEND,
    .build      = clear_level,
    .rows = {
        "##############################",
        "##..........................##",
        "#........................D...#",
        "#.......................####.#",
        "#......o......o.....===......#",
        "#.....===....===.............#",
        "#............................#",
        "#..==.....................o..#",
        "#........................===.#",
        "#.......==...................#",
        "#.............oo.....==......#",
        "#.P.....................oo...#",
        "#############^^^####~~~~######",
        "##############################",
    },
};

// ── The game ──────────────────────────────────────────────────────────────────

// The level says "a coin here"; these say what that means
static void spawn_player(const OPXSpawnContext* ctx) {
    Game* game = ctx->userData;
    game->start = vec2(ctx->entity->position.x, ctx->entity->position.y);
    game->hero  = opx_platformer_make(game->start, vec2(2.5f, 4));
}

static void spawn_coin(const OPXSpawnContext* ctx) {
    Game* game = ctx->userData;
    if (game->coinCount == MAX_COINS) return;
    game->taken[game->coinCount] = false;
    game->coins[game->coinCount++] = vec2(ctx->entity->position.x, ctx->entity->position.y);
}

static void spawn_door(const OPXSpawnContext* ctx) {
    ((Game*)ctx->userData)->door = vec2(ctx->entity->position.x, ctx->entity->position.y);
}

static bool start(OpxiumEngine* engine, void* userData) {
    Game* game = userData;
    game->heroArt = opx_assets_pixels(engine, "hero", &HERO);
    game->coinArt = opx_assets_pixels(engine, "coin", &COIN);
    game->doorArt = opx_assets_pixels(engine, "door", &DOOR);
    game->glow    = opx_assets_shader(engine, "glow.frag");

    opx_scene_register(engine, "player", spawn_player, game);
    opx_scene_register(engine, "coin", spawn_coin, game);
    opx_scene_register(engine, "door", spawn_door, game);
    opx_level_register(engine, "meadow", &MEADOW, game);
    opx_level_register(engine, "cave", &CAVE, game);
    opx_scene_change(engine, "meadow");
    return true;
}

static bool touching(Vec2 a, Vec2 b, float distance) {
    return fabsf(a.x - b.x) < distance && fabsf(a.y - b.y) < distance;
}

// Every frame: what does the player want, and what should it look like?
static void update(OpxiumEngine* engine, float dt, void* userData) {
    Game* game = userData;
    const OPXInput* in = &engine->input;
    if (opx_action_pressed(in, "quit"))  opxium_engine_request_quit(engine);
    if (opx_action_pressed(in, "jump"))  game->jumpPressed = true;
    if (opx_action_released(in, "jump")) game->jumpReleased = true;
    if (!engine->sceneLoaded) return;

    float run = (float)opx_action_down(in, "right") - (float)opx_action_down(in, "left");
    game->hero.velocity.x = run * 60.0f;
    if (run != 0.0f) game->facingLeft = run < 0.0f;

    opx_art_play(&game->heroAnim, game->heroArt, !game->hero.grounded ? "air" : run != 0.0f ? "run" : "idle");
    opx_art_play(&game->coinAnim, game->coinArt, NULL);
    opx_art_play(&game->doorAnim, game->doorArt, NULL);
    opx_art_update(&game->heroAnim, dt);
    opx_art_update(&game->coinAnim, dt);
    game->flash = fmaxf(game->flash - dt, 0.0f);

    const OPXTilemap* map = &engine->scene.map;
    opx_camera_follow(&engine->camera, game->hero.position, dt, 8.0f);
    opx_camera_clamp(&engine->camera, vec2(0, 0), vec2((float)map->width * map->tileSize, (float)map->height * map->tileSize));
}

// Sixty times a second, however fast the screen is: move, and see what was touched
static void fixed_update(OpxiumEngine* engine, float dt, void* userData) {
    Game* game = userData;
    if (!engine->sceneLoaded) return;
    const OPXTilemap* map = &engine->scene.map;
    OPXPlatformBody* hero = &game->hero;
    OPXPlatformConfig physics = opx_platformer_default_config(map->tileSize);

    if (game->jumpPressed)  opx_platformer_press_jump(hero, &physics);
    if (game->jumpReleased) opx_platformer_release_jump(hero, &physics);
    game->jumpPressed = game->jumpReleased = false;
    opx_platformer_step(map, hero, &physics, dt);

    for (int i = 0; i < game->coinCount; i++) {
        if (game->taken[i] || !touching(hero->position, game->coins[i], 6)) continue;
        game->taken[i] = true;
        game->collected++;
        game->flash = 0.25f;
    }
    if (opx_platformer_below_map(map, hero) ||
        opx_tilemap_touches_flag(map, hero->position, vec2(1.5f, 2), OPX_TILE_HAZARD))
        *hero = opx_platformer_make(game->start, hero->halfExtents);

    if (game->collected == game->coinCount && touching(hero->position, game->door, 6))
        opx_scene_change(engine, engine->scene.map.width == 40 ? "cave" : "meadow");
}

static void draw(OpxiumEngine* engine, float dt, void* userData) {
    (void)dt;
    Game* game = userData;
    if (!engine->sceneLoaded) return;   // the engine draws the level's tiles itself

    opx_art_draw(engine, &game->doorAnim, vec3(game->door.x, game->door.y + 4, 0), false);
    for (int i = 0; i < game->coinCount; i++)
        if (!game->taken[i]) opx_art_draw(engine, &game->coinAnim, vec3(game->coins[i].x, game->coins[i].y + 3, 0), false);

    // The hero glows for a moment after a coin, so it needs more than opx_art_draw
    Vec2 feet = vec2(game->hero.position.x, game->hero.position.y + game->hero.halfExtents.y);
    OPXSpriteDraw hero = opx_art_world_sprite(engine, &game->heroAnim, vec3(feet.x, feet.y, 0));
    hero.flipX     = game->facingLeft;
    hero.layer     = OPX_LAYER_OVERLAY;
    hero.shader    = game->glow;
    hero.params[0] = game->flash * 3.0f;
    opx_sprite_draw(&engine->sprites, &hero);
}

static void ui(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    (void)engine; (void)input; (void)dt;
    Game* game = userData;
    static char text[64];   // the UI reads it after this function is done
    int left = game->coinCount - game->collected;
    int length = left > 0 ? snprintf(text, sizeof(text), "%d coin%s to go", left, left == 1 ? "" : "s")
                          : snprintf(text, sizeof(text), "To the door!");
    CLAY(CLAY_ID("Score"), {.layout = {.padding = CLAY_PADDING_ALL(16)}}) {
        CLAY_TEXT(((Clay_String){.length = length, .chars = text}),
                  CLAY_TEXT_CONFIG({.fontSize = 28, .textColor = {255, 255, 255, 255}}));
    }
}

int main(void) {
    static Game game;
    return opx_game_run(&(OPXGame){
        .data        = &game,
        .start       = start,
        .update      = update,
        .fixedUpdate = fixed_update,
        .draw        = draw,
        .ui          = ui,
    });
}
