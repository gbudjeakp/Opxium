#include "scripts/game.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define HERO_HALF_W  5.0f
#define HERO_HALF_H  8.0f

// ── Spawners: the level says "a coin here", these make it so ─────────────────────────

static void spawn_player(const OPXSpawnContext* ctx) {
    Game* game = ctx->userData;
    Vec3 p = ctx->entity->position;

    memset(&game->hero, 0, sizeof(game->hero));
    game->spawn = vec2(p.x, p.y);
    game->hero.body25   = opx_body25_make(vec2(p.x, p.y), p.z, vec2(HERO_HALF_W, 4.0f));
    game->hero.platform = opx_platformer_make(vec2(p.x, p.y), vec2(HERO_HALF_W, HERO_HALF_H));
    opx_art_play(&game->hero.anim, game->characters, "idle");
    game->changingScene = false;
}

static OPXEntity spawn_animated(const OPXSpawnContext* ctx, OPXComponentID tag, const char* clip) {
    Game* game = ctx->userData;
    OPXEntity e = opx_entity_create(ctx->world);

    Transform* transform = opx_component_add(ctx->world, e, game->cTransform);
    transform->position = ctx->entity->position;

    TileSprite* sprite = opx_component_add(ctx->world, e, game->cTileSprite);
    opx_art_play(&sprite->anim, game->tiles, clip);

    opx_component_add(ctx->world, e, tag);
    return e;
}

static void spawn_coin(const OPXSpawnContext* ctx) {
    spawn_animated(ctx, ((Game*)ctx->userData)->cCoin, "coin");
}

static void spawn_flag(const OPXSpawnContext* ctx) {
    spawn_animated(ctx, ((Game*)ctx->userData)->cFlag, "flag");
}

// ── A system: runs once per frame for every entity that has a TileSprite ─────────────

static void animate_sprites(OPXWorld* world, OPXEntity entity, float dt, void* userData) {
    Game* game = userData;
    TileSprite* sprite = opx_component_get(world, entity, game->cTileSprite);
    opx_art_update(&sprite->anim, dt);
}

// ── Setup ─────────────────────────────────────────────────────────────────────

bool game_start(OpxiumEngine* engine, void* userData) {
    Game* game = userData;

    // Pictures are found by name under assets/ and cut into frames: tiles are 18 px, characters
    // 24 px. A clip gives a run of frames a name: first frame, how many, frames per second.
    // (`make art FILE=... CELL=18x18` shows a picture with its frames numbered.)
    game->tiles = opx_assets_sheet(engine, "tilesets/tiles.png", 18, 18, 0);
    opx_art_clip(game->tiles, "coin", 151, 2, 4);
    opx_art_clip(game->tiles, "flag", 111, 2, 4);

    game->characters = opx_assets_sheet(engine, "sprites/characters.png", 24, 24, 0);
    opx_art_clip(game->characters, "idle", 9, 1, 1);
    opx_art_clip(game->characters, "walk", 9, 2, 8);

    game->coinSound = opx_assets_sound(engine, "sfx/coin.ogg");
    game->jumpSound = opx_assets_sound(engine, "sfx/jump.ogg");
    game->landSound = opx_assets_sound(engine, "sfx/land.ogg");
    game->winSound  = opx_assets_sound(engine, "sfx/win.ogg");

    // Components must be registered once, before any entity uses them
    game->cTransform  = opx_component_register(&engine->ecs, sizeof(Transform));
    game->cTileSprite = opx_component_register(&engine->ecs, sizeof(TileSprite));
    game->cCoin       = opx_component_register(&engine->ecs, sizeof(Coin));
    game->cFlag       = opx_component_register(&engine->ecs, sizeof(Flag));

    opx_system_add(&engine->ecs, OPX_PHASE_UPDATE, opx_mask(game->cTileSprite, -1, -1, -1, -1, -1, -1, -1),
                   animate_sprites, game);

    // Say what "player", "coin" and "flag" mean in a level
    opx_scene_register(engine, "player", spawn_player, game);
    opx_scene_register(engine, "coin", spawn_coin, game);
    opx_scene_register(engine, "flag", spawn_flag, game);

    levels_register(engine);
    opx_scene_change(engine, "island");
    return true;
}

// ── Reading the hero ──────────────────────────────────────────────────────────

Vec3 hero_feet(const Game* game, const OpxiumEngine* engine) {
    if (engine->scene.mode == OPX_SCENE_TOPDOWN_25D) {
        const OPXBody25* b = &game->hero.body25;
        return vec3(b->position.x, b->position.y, b->z);
    }
    const OPXPlatformBody* b = &game->hero.platform;
    return vec3(b->position.x, b->position.y + b->halfExtents.y, 0.0f);
}

Vec3 hero_center(const Game* game, const OpxiumEngine* engine) {
    if (engine->scene.mode == OPX_SCENE_TOPDOWN_25D) return hero_feet(game, engine);
    const OPXPlatformBody* b = &game->hero.platform;
    return vec3(b->position.x, b->position.y, 0.0f);
}

// ── Once per frame: read the keyboard, animate, move the camera ──────────────────────

void game_update(OpxiumEngine* engine, float dt, void* userData) {
    Game* game = userData;
    const OPXInput* in = &engine->input;
    Intent* intent = &game->intent;

    if (opx_action_pressed(in, "quit")) opxium_engine_request_quit(engine);

    // "held" states are read fresh every frame...
    intent->moveX = (opx_action_down(in, "right") ? 1.0f : 0.0f) - (opx_action_down(in, "left") ? 1.0f : 0.0f);
    intent->moveY = (opx_action_down(in, "down") ? 1.0f : 0.0f) - (opx_action_down(in, "up") ? 1.0f : 0.0f);

    // ...but a press lasts only one frame, so remember it until a fixed step uses it
    if (opx_action_pressed(in, "jump")) intent->jumpPressed = true;
    if (opx_action_released(in, "jump")) intent->jumpReleased = true;
    if (opx_action_pressed(in, "down")) intent->dropPressed = true;

    if (!engine->sceneLoaded) return;

    // Walk animation while moving, standing frame otherwise
    Hero* hero = &game->hero;
    bool moving = intent->moveX != 0.0f ||
                  (engine->scene.mode == OPX_SCENE_TOPDOWN_25D && intent->moveY != 0.0f);
    opx_art_play(&hero->anim, game->characters, moving ? "walk" : "idle");
    opx_art_update(&hero->anim, dt);
    if (intent->moveX < 0.0f) hero->facingLeft = true;
    if (intent->moveX > 0.0f) hero->facingLeft = false;

    // The camera glides after the hero and never shows past the edge of the map
    const OPXTilemap* map = &engine->scene.map;
    Vec3 feet = hero_feet(game, engine);
    opx_camera_follow(&engine->camera, vec2(feet.x, feet.y), dt, 8.0f);
    opx_camera_clamp(&engine->camera, vec2(0, 0),
                     vec2((float)map->width * map->tileSize, (float)map->height * map->tileSize));
}

// ── Touching coins and the flag ───────────────────────────────────────────────

typedef struct {
    Game*         game;
    OpxiumEngine* engine;
    Vec3          hero;
} Touch;

static bool touching(const Transform* t, Vec3 hero, float radius) {
    float dx = t->position.x - hero.x, dy = t->position.y - hero.y;
    return dx * dx + dy * dy < radius * radius && fabsf(t->position.z - hero.z) < 1.2f;
}

static bool collect_coin(OPXWorld* world, OPXEntity entity, void* userData) {
    Touch* touch = userData;
    const Transform* t = opx_component_get(world, entity, touch->game->cTransform);
    if (touching(t, touch->hero, 11.0f)) {
        opx_entity_destroy(world, entity);
        touch->game->score++;
        opx_sound_play(touch->engine->audio, touch->game->coinSound);
    }
    return true;   // keep looking at the other coins
}

static bool reach_flag(OPXWorld* world, OPXEntity entity, void* userData) {
    Touch* touch = userData;
    Game* game = touch->game;
    const Transform* t = opx_component_get(world, entity, game->cTransform);
    if (game->changingScene || !touching(t, touch->hero, 14.0f)) return true;

    // The flag takes you to the other kind of level
    bool onIsland = touch->engine->scene.mode == OPX_SCENE_TOPDOWN_25D;
    game->changingScene = true;
    opx_sound_play(touch->engine->audio, game->winSound);
    opx_scene_change(touch->engine, onIsland ? "tower" : "island");
    return false;
}

int game_coins_left(Game* game, OpxiumEngine* engine) {
    int count = 0;
    OPXWorld* world = &engine->ecs;
    for (uint32_t e = 0; e < OPX_MAX_ENTITIES; e++)
        if (world->alive[e] && opx_component_has(world, e, game->cCoin)) count++;
    return count;
}

// ── At a constant 60 steps a second: move the hero ───────────────────────────────

void game_fixed_update(OpxiumEngine* engine, float dt, void* userData) {
    Game* game = userData;
    if (!engine->sceneLoaded) return;

    if (engine->scene.mode == OPX_SCENE_TOPDOWN_25D) island_step(game, engine, dt);
    else tower_step(game, engine, dt);

    // The steps have used up the presses
    game->intent.jumpPressed = game->intent.jumpReleased = game->intent.dropPressed = false;

    Touch touch = {game, engine, hero_center(game, engine)};
    opx_world_each(&engine->ecs, opx_mask(game->cCoin, game->cTransform, -1, -1, -1, -1, -1, -1), collect_coin, &touch);
    opx_world_each(&engine->ecs, opx_mask(game->cFlag, game->cTransform, -1, -1, -1, -1, -1, -1), reach_flag, &touch);
}

// ── Drawing ───────────────────────────────────────────────────────────────────

typedef struct {
    Game*         game;
    OpxiumEngine* engine;
} DrawContext;

static bool draw_animated(OPXWorld* world, OPXEntity entity, void* userData) {
    DrawContext* ctx = userData;
    Game* game = ctx->game;
    OpxiumEngine* engine = ctx->engine;

    const Transform* t = opx_component_get(world, entity, game->cTransform);
    const TileSprite* s = opx_component_get(world, entity, game->cTileSprite);

    Vec2 screen = opx_camera_world_to_screen(&engine->camera, t->position);
    OPXSpriteDraw d = opx_art_sprite(&s->anim, roundf(screen.x), roundf(screen.y), engine->camera.zoom);
    d.depth = opx_camera_depth(&engine->camera, t->position);
    opx_sprite_draw(&engine->sprites, &d);
    return true;
}

static void draw_hero(Game* game, OpxiumEngine* engine) {
    const OPXCamera* cam = &engine->camera;
    const Hero* hero = &game->hero;
    Vec3 feet = hero_feet(game, engine);

    // In 2.5D a shadow on the ground shows how high the hero is in the air
    if (engine->scene.mode == OPX_SCENE_TOPDOWN_25D) {
        float ground = opx_body25_ground_height(&engine->scene.map, &hero->body25);
        Vec2 shadow = opx_camera_world_to_screen(cam, vec3(feet.x, feet.y, ground));
        float w = 10.0f * cam->zoom, h = 4.0f * cam->zoom;
        opx_sprites_rect(&engine->sprites, roundf(shadow.x - w * 0.5f), roundf(shadow.y - h * 0.5f), w, h,
                         0, 0, 0, 130, OPX_LAYER_OBJECTS, opx_camera_depth(cam, vec3(feet.x, feet.y, ground)) - 0.5f);
    }

    OPXSpriteDraw d = opx_art_world_sprite(engine, &hero->anim, feet);
    d.origin.y = 0.92f;   // the feet are a little above the bottom of the picture
    d.flipX    = hero->facingLeft;
    opx_sprite_draw(&engine->sprites, &d);
}

void game_draw(OpxiumEngine* engine, float dt, void* userData) {
    (void)dt;
    Game* game = userData;
    if (!engine->sceneLoaded) return;   // the engine already drew the tilemap for us

    DrawContext ctx = {game, engine};
    opx_world_each(&engine->ecs, opx_mask(game->cTileSprite, game->cTransform, -1, -1, -1, -1, -1, -1),
                   draw_animated, &ctx);
    draw_hero(game, engine);
}
