#include "scripts/game.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

// Frame numbers in the two sprite sheets (see assets/)
#define COIN_FIRST   151   // tiles.png: a spinning coin is frames 151 and 152
#define FLAG_FIRST   111   // tiles.png: a waving flag is frames 111 and 112
#define HERO_IDLE    9     // characters.png: the hero is frames 9 and 10
#define HERO_WALK    9

#define HERO_HALF_W  5.0f
#define HERO_HALF_H  8.0f

// ── Spawners: the scene file says "put a coin at tile (5, 7)", these make it so ──────

static void spawn_player(const OPXSpawnContext* ctx) {
    Game* game = ctx->userData;
    Vec3 p = ctx->entity->position;

    memset(&game->hero, 0, sizeof(game->hero));
    game->spawn = vec2(p.x, p.y);
    game->hero.body25   = opx_body25_make(vec2(p.x, p.y), p.z, vec2(HERO_HALF_W, 4.0f));
    game->hero.platform = opx_platformer_make(vec2(p.x, p.y), vec2(HERO_HALF_W, HERO_HALF_H));
    opx_anim_play(&game->hero.anim, opx_anim_clip(HERO_IDLE, 1, 1, true));
    game->changingScene = false;
}

static OPXEntity spawn_animated(const OPXSpawnContext* ctx, OPXComponentID tag, int firstFrame) {
    Game* game = ctx->userData;
    OPXEntity e = opx_entity_create(ctx->world);

    Transform* transform = opx_component_add(ctx->world, e, game->cTransform);
    transform->position = ctx->entity->position;

    TileSprite* sprite = opx_component_add(ctx->world, e, game->cTileSprite);
    opx_anim_play(&sprite->anim, opx_anim_clip(firstFrame, 2, 4.0f, true));

    opx_component_add(ctx->world, e, tag);
    return e;
}

static void spawn_coin(const OPXSpawnContext* ctx) {
    spawn_animated(ctx, ((Game*)ctx->userData)->cCoin, COIN_FIRST);
}

static void spawn_flag(const OPXSpawnContext* ctx) {
    spawn_animated(ctx, ((Game*)ctx->userData)->cFlag, FLAG_FIRST);
}

// ── A system: runs once per frame for every entity that has a TileSprite ─────────────

static void animate_sprites(OPXWorld* world, OPXEntity entity, float dt, void* userData) {
    Game* game = userData;
    TileSprite* sprite = opx_component_get(world, entity, game->cTileSprite);
    opx_anim_update(&sprite->anim, dt);
}

// ── Setup ─────────────────────────────────────────────────────────────────────

bool game_init(Game* game, OpxiumEngine* engine) {
    // Files are loaded by name, relative to assets/ and audio/
    // Pictures are cut into a grid of frames: tiles are 18 px, characters 24 px, no gaps
    OPXTileset tileset;
    if (!opx_assets_tileset(engine, "tilesets/tiles.png", 18, 18, 0, &tileset)) return false;
    game->tiles     = tileset.texture;
    game->tileSheet = tileset.sheet;

    game->characters = opx_assets_texture(engine, "sprites/characters.png");
    int w, h;
    if (!opx_texture_size(&engine->sprites, game->characters, &w, &h)) return false;
    game->charSheet = opx_sheet_make(w, h, 24, 24, 0);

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

    // Tell the scene loader what "player", "coin" and "flag" mean in scene files
    opx_scene_register(engine, "player", spawn_player, game);
    opx_scene_register(engine, "coin", spawn_coin, game);
    opx_scene_register(engine, "flag", spawn_flag, game);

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
    opx_anim_play(&hero->anim, moving ? opx_anim_clip(HERO_WALK, 2, 8.0f, true) : opx_anim_clip(HERO_IDLE, 1, 1, true));
    opx_anim_update(&hero->anim, dt);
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
    OPXSpriteDraw d = opx_sprite_frame(game->tiles, &game->tileSheet, opx_anim_frame(&s->anim),
                                       roundf(screen.x), roundf(screen.y), engine->camera.zoom);
    d.depth = opx_camera_depth(&engine->camera, t->position);
    opx_sprite_draw(&engine->sprites, &d);
    return true;
}

static void draw_hero(Game* game, OpxiumEngine* engine) {
    const OPXCamera* cam = &engine->camera;
    const Hero* hero = &game->hero;
    Vec3 feet = hero_feet(game, engine);
    Vec2 screen = opx_camera_world_to_screen(cam, feet);

    // In 2.5D a shadow on the ground shows how high the hero is in the air
    if (engine->scene.mode == OPX_SCENE_TOPDOWN_25D) {
        float ground = opx_body25_ground_height(&engine->scene.map, &hero->body25);
        Vec2 shadow = opx_camera_world_to_screen(cam, vec3(feet.x, feet.y, ground));
        float w = 10.0f * cam->zoom, h = 4.0f * cam->zoom;
        opx_sprites_rect(&engine->sprites, roundf(shadow.x - w * 0.5f), roundf(shadow.y - h * 0.5f), w, h,
                         0, 0, 0, 130, OPX_LAYER_OBJECTS, opx_camera_depth(cam, vec3(feet.x, feet.y, ground)) - 0.5f);
    }

    OPXSpriteDraw d = opx_sprite_frame(game->characters, &game->charSheet, opx_anim_frame(&hero->anim),
                                       roundf(screen.x), roundf(screen.y), cam->zoom);
    d.origin = vec2(0.5f, 0.92f);   // the feet are near the bottom of the picture
    d.flipX  = hero->facingLeft;
    d.depth  = opx_camera_depth(cam, feet);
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
