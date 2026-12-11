#include "scripts/game.h"

// The island is a 2.5D scene: the hero walks around a map that has height and can jump up onto
// ledges. All the physics is in OPXBody25; this file only decides what to ask it for.

#define WALK_SPEED   70.0f   // world units per second (a tile is 18 units)
#define JUMP_LEVELS  1.6f    // how many height levels a jump reaches

void island_step(Game* game, OpxiumEngine* engine, float dt) {
    OPXBody25* body = &game->hero.body25;
    const Intent* intent = &game->intent;
    OPXBody25Config physics = opx_body25_default_config();

    // Walk in the direction the player is holding. Diagonals must not be faster.
    Vec2 direction = vec2(intent->moveX, intent->moveY);
    if (vec2_len(direction) > 1.0f) direction = vec2_norm(direction);
    body->velocity = vec2_scale(direction, WALK_SPEED);

    if (intent->jumpPressed && opx_body25_jump(body, &physics, JUMP_LEVELS))
        opx_sound_play(engine->audio, game->jumpSound);

    opx_body25_step(&engine->scene.map, body, &physics, dt);

    if (body->justLanded) opx_sound_play(engine->audio, game->landSound);
}
