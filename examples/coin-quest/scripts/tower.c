#include "scripts/game.h"

// The tower is a side-view scene: gravity pulls the hero down the screen, and the hero runs and
// jumps across platforms. All the physics is in OPXPlatformBody; this file decides what to ask.

#define RUN_TILES_PER_SECOND 8.0f

void tower_step(Game* game, OpxiumEngine* engine, float dt) {
    const OPXTilemap* map = &engine->scene.map;
    OPXPlatformBody* body = &game->hero.platform;
    const Intent* intent = &game->intent;
    OPXPlatformConfig physics = opx_platformer_default_config(map->tileSize);

    body->velocity.x = intent->moveX * RUN_TILES_PER_SECOND * map->tileSize;

    if (intent->jumpPressed)  opx_platformer_press_jump(body, &physics);
    if (intent->jumpReleased) opx_platformer_release_jump(body, &physics);
    if (intent->dropPressed)  opx_platformer_drop_down(body);

    opx_platformer_step(map, body, &physics, dt);

    if (body->justJumped) opx_sound_play(engine->audio, game->jumpSound);
    if (body->justLanded) opx_sound_play(engine->audio, game->landSound);

    // Falling out of the bottom of the map, or touching spikes, puts the hero back at the start
    bool hitSpikes = opx_tilemap_touches_flag(map, body->position, body->halfExtents, OPX_TILE_HAZARD);
    if (hitSpikes || opx_platformer_below_map(map, body)) {
        *body = opx_platformer_make(game->spawn, body->halfExtents);
        opx_sound_play(engine->audio, game->landSound);
    }
}
