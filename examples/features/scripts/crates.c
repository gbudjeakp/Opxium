#include "scripts/features.h"
#include <math.h>

// Sizes are in metres here, because that is what the physics world expects: a crate is 0.8 wide
#define GROUND 12.0f
#define CRATE  0.8f
#define THROW  20.0f   // metres per second
#define VIEW_H 14.0f

static const uint8_t WOOD[3] = {206, 150, 84}, PLANK[3] = {170, 116, 64}, STONE[3] = {92, 104, 140};

static uint32_t add_box(OPXPhysicsWorld* world, float x, float y, float w, float h, float mass) {
    uint32_t id = opx_body_create(world, vec3(x, y, 0), mass);
    opx_collider_add_box(world, id, vec3(w / 2, h / 2, 0.5f));
    opx_body_set_2d(world, id);   // everything stays in the plane of the screen
    return id;
}

// A thud where two things meet, as loud as they were fast
static void on_hit(OPXContact* contact, void* userData) {
    Crates* c = userData;
    if (contact->speed < 2.0f) return;
    opx_sound_set_volume(c->engine->audio, c->knock, fminf(contact->speed / 12.0f, 1.0f));
    opx_sound_play_at(c->engine->audio, c->knock, contact->contactPoint);
}

void crates_reset(Crates* c, OpxiumEngine* engine) {
    OPXPhysicsWorld* world = &engine->physics;
    for (uint32_t id = 0; id < world->bodyCount; id++) opx_body_destroy(world, id);
    for (int i = 0; i < BALL_COUNT; i++) c->balls[i] = OPX_INVALID_BODY;
    c->thrown = 0;

    add_box(world, 12, GROUND + 1, 60, 2, 0);                       // mass 0: the ground, and two posts
    add_box(world, 18.6f, GROUND - 1.5f, 0.4f, 3, 0);
    add_box(world, 22.4f, GROUND - 1.5f, 0.4f, 3, 0);
    for (int row = 0; row < 7; row++)                               // a pyramid
        for (int i = 0; i < 7 - row; i++)
            add_box(world, 8.5f + ((float)i + (float)row * 0.5f) * (CRATE + 0.02f), GROUND - CRATE * ((float)row + 0.5f), CRATE, CRATE, 1);
    add_box(world, 20.5f, GROUND - 3.1f, 5, 0.2f, 2);               // a plank on the posts, with a tower on it
    for (int i = 0; i < 5; i++) add_box(world, 20.5f, GROUND - 3.2f - CRATE * ((float)i + 0.5f), CRATE, CRATE, 1);
}

void crates_init(Crates* c, OpxiumEngine* engine) {
    c->engine = engine;
    c->knock  = opx_sound_create_tone(engine->audio, 150.0f, 0.08f);
    engine->physics.gravity           = vec3(0, 9.81f, 0);          // Y grows down the screen in this game
    engine->physics.onCollision       = on_hit;
    engine->physics.collisionUserData = c;
    crates_reset(c, engine);
}

static Vec2 hand(void) { return vec2(2, GROUND - 3); }

static void throw_ball(Crates* c, OPXPhysicsWorld* world) {
    uint32_t* ball = &c->balls[c->thrown++ % BALL_COUNT];
    opx_body_destroy(world, *ball);
    *ball = opx_body_create(world, vec3(hand().x, hand().y, 0), 8);
    opx_collider_add_sphere(world, *ball, 0.35f);
    opx_body_set_2d(world, *ball);
    Vec2 way = vec2_norm(vec2_sub(c->aim, hand()));
    opx_body_get(world, *ball)->velocity = vec3(way.x * THROW, way.y * THROW, 0);
}

void crates_update(Crates* c, OpxiumEngine* engine, bool mouseFree) {
    OPXCamera* cam = &engine->camera;
    cam->projection = OPX_PROJ_FLAT;
    cam->zoom       = cam->viewH / VIEW_H;
    cam->position   = vec2(cam->viewW / cam->zoom / 2, VIEW_H / 2);
    c->aim = opx_camera_screen_to_world(cam, engine->input.mouse, 0);

    if (opx_action_pressed(&engine->input, "regenerate")) crates_reset(c, engine);
    if (mouseFree && opx_action_pressed(&engine->input, "throw")) throw_ball(c, &engine->physics);

    Vec2 from = hand(), far = vec2_add(from, vec2_scale(vec2_norm(vec2_sub(c->aim, from)), 60));
    c->blocked = opx_physics_raycast(&engine->physics, vec3(from.x, from.y, 0), vec3(far.x, far.y, 0), OPX_INVALID_BODY, &c->hit);
    if (!c->blocked) c->hit.point = vec3(far.x, far.y, 0);
}

void crates_draw(Crates* c, OpxiumEngine* engine) {
    static const uint8_t aim[3] = {200, 70, 90}, spark[3] = {255, 200, 200}, ball[3] = {120, 170, 250}, spot[3] = {190, 215, 255};
    const OPXPhysicsWorld* world = &engine->physics;
    for (uint32_t i = 0; i < world->colliderCount; i++) {
        const OPXCollider* shape = &world->colliders[i];
        if (!shape->active) continue;
        const OPXRigidBody* b = &world->bodies[shape->body];
        Vec3 half = shape->aabb.halfExtents;
        bool round = shape->type == OPX_COLLIDER_SPHERE;
        if (round) half = vec3(shape->sphere.radius, shape->sphere.radius, 0);
        const uint8_t* color = round ? ball : b->isStatic ? STONE : half.x > 1 ? PLANK : WOOD;

        OPXSpriteDraw s = opx_sprite(engine->sprites.whiteTexture, 0, 0);
        s.src      = (OPXRect){0, 0, 1, 1};
        s.pos      = opx_camera_world_to_screen(&engine->camera, b->position);
        s.origin   = vec2(0.5f, 0.5f);
        s.rotation = 2 * atan2f(b->rotation.z, b->rotation.w);
        s.layer    = OPX_LAYER_OBJECTS;
        if (round) {   // four squares at different angles look round enough; a spot off centre shows it rolling
            s.size = vec2_scale(vec2(half.x, half.y), 1.6f * engine->camera.zoom);
            for (int k = 0; k < 3; k++) s.color[k] = color[k];
            for (int turn = 0; turn < 4; turn++, s.rotation += 3.14159f / 8) opx_sprite_draw(&engine->sprites, &s);
            Vec3 at = vec3_add(b->position, quat_rotate(b->rotation, vec3(half.x * 0.5f, 0, 0)));
            draw_world_rect(engine, at.x - 0.06f, at.y - 0.06f, 0.12f, 0.12f, spot, OPX_LAYER_OBJECTS);
            continue;
        }
        for (int part = 0; part < 2; part++) {   // a darker edge, then the inside
            float inset = part == 0 ? 0.0f : 0.06f;
            s.size = vec2_scale(vec2(half.x - inset, half.y - inset), 2 * engine->camera.zoom);
            for (int k = 0; k < 3; k++) s.color[k] = part == 0 ? (uint8_t)(color[k] * 0.7f) : color[k];
            opx_sprite_draw(&engine->sprites, &s);
        }
    }
    Vec2 to = vec2(c->hit.point.x, c->hit.point.y);
    draw_world_line(engine, hand(), to, aim);
    if (c->blocked) draw_world_rect(engine, to.x - 0.08f, to.y - 0.08f, 0.16f, 0.16f, spark, OPX_LAYER_OVERLAY);
}
