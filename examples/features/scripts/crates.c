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

// Page 4: a pyramid, and a tower on a plank
static void build_piles(OPXPhysicsWorld* world) {
    add_box(world, 12, GROUND + 1, 60, 2, 0);                       // mass 0: the ground, and two posts
    add_box(world, 18.6f, GROUND - 1.5f, 0.4f, 3, 0);
    add_box(world, 22.4f, GROUND - 1.5f, 0.4f, 3, 0);
    for (int row = 0; row < 7; row++)                               // a pyramid
        for (int i = 0; i < 7 - row; i++)
            add_box(world, 8.5f + ((float)i + (float)row * 0.5f) * (CRATE + 0.02f), GROUND - CRATE * ((float)row + 0.5f), CRATE, CRATE, 1);
    add_box(world, 20.5f, GROUND - 3.1f, 5, 0.2f, 2);               // a plank on the posts, with a tower on it
    for (int i = 0; i < 5; i++) add_box(world, 20.5f, GROUND - 3.2f - CRATE * ((float)i + 0.5f), CRATE, CRATE, 1);
}

static uint32_t add_polygon(OPXPhysicsWorld* world, float x, float y, int corners, float radius, float mass) {
    Vec2 points[8];
    for (int i = 0; i < corners; i++) {   // the first side lies flat on the ground
        float angle = 1.5707963f + 3.1415927f * (2 * (float)i + 1) / (float)corners;
        points[i] = vec2(cosf(angle) * radius, sinf(angle) * radius);
    }
    uint32_t id = opx_body_create(world, vec3(x, y, 0), mass);
    opx_collider_add_polygon(world, id, points, corners, 0.5f);
    opx_body_set_2d(world, id);
    return id;
}

static void build_car(Crates* c, OPXPhysicsWorld* world, float x) {
    const Vec3 flat = vec3(0, 0, 1);      // in 2D every hinge turns around Z
    c->car = add_box(world, x, GROUND - 0.65f, 2, 0.4f, 3);
    uint32_t roof = opx_collider_add_box(world, c->car, vec3(0.5f, 0.2f, 0.5f));   // a second shape on the same body
    opx_collider_get(world, roof)->offset = vec3(-0.1f, -0.4f, 0);
    for (int i = 0; i < 2; i++) {
        Vec3 at = vec3(x + (i ? 0.7f : -0.7f), GROUND - 0.4f, 0);
        uint32_t wheel = opx_body_create(world, at, 1);
        opx_collider_add_sphere(world, wheel, 0.38f);
        opx_body_set_2d(world, wheel);
        opx_body_get(world, wheel)->friction = 1;
        c->motors[i] = opx_joint_hinge(world, c->car, wheel, at, flat);
    }
}

// Page 5: what joints are for
static void build_machines(Crates* c, OPXPhysicsWorld* world) {
    const Vec3 flat = vec3(0, 0, 1);
    uint32_t left = add_box(world, -8, GROUND + 1, 32, 2, 0), right = add_box(world, 30, GROUND + 1, 32, 2, 0);
    uint32_t sky = opx_body_create(world, vec3(0, 0, 0), 0);        // a static body to hang things from

    uint32_t last = left;                                           // a bridge: planks with hinges
    for (int i = 0; i < 8; i++) {
        uint32_t plank = add_box(world, 8.375f + 0.75f * (float)i, GROUND + 0.1f, 0.71f, 0.2f, 1.5f);
        opx_joint_hinge(world, last, plank, vec3(8 + 0.75f * (float)i, GROUND + 0.1f, 0), flat);
        last = plank;
    }
    opx_joint_hinge(world, last, right, vec3(14, GROUND + 0.1f, 0), flat);
    build_car(c, world, 4);

    last = sky;                                                     // a chain with a heavy ball, held to the side
    Vec3 top = vec3(15.5f, 3, 0), way = vec3(-0.8f, 0.6f, 0);
    for (int i = 0; i < 8; i++) {
        Vec3 from = vec3_add(top, vec3_scale(way, 0.6f * (float)i));
        uint32_t link = opx_body_create(world, vec3_add(from, vec3_scale(way, 0.3f)), 0.5f);
        opx_collider_add_capsule(world, link, 0.06f, 0.2f);         // along Y, so turn it along the chain
        opx_body_move(world, link, opx_body_get(world, link)->position, quat_axis_angle(flat, atan2f(way.y, way.x) - 1.5707963f));
        opx_body_set_2d(world, link);
        opx_body_get(world, link)->linearDamping = 0;               // no drag, so it swings on
        opx_joint_ball(world, last, link, from);
        last = link;
    }
    Vec3 end = vec3_add(top, vec3_scale(way, 4.8f));
    uint32_t ball = opx_body_create(world, vec3_add(end, vec3_scale(way, 0.7f)), 12);
    opx_collider_add_sphere(world, ball, 0.7f);
    opx_body_set_2d(world, ball);
    opx_body_get(world, ball)->linearDamping = 0;
    opx_joint_ball(world, last, ball, end);

    for (int i = 0; i < 5; i++) add_polygon(world, 19.2f, GROUND - 0.433f * (2 * (float)i + 1), 6, 0.5f, 1);   // what it hits
    add_polygon(world, 19.2f, GROUND - 4.33f - 0.3f, 3, 0.6f, 1);

    uint32_t tray = add_box(world, 5, 6.5f, 3.2f, 0.25f, 2);        // a tray on two springs: throw something on it
    for (int i = 0; i < 2; i++) {
        float x = i ? 6.4f : 3.6f;
        opx_joint_spring(world, sky, tray, vec3(x, 3, 0), vec3(x, 6.4f, 0), 1.2f, 0.1f);
    }

    uint32_t wall = add_box(world, 22.9f, 5.5f, 0.4f, 1, 0);        // a shelf that is glued on, until it is hit too hard
    uint32_t shelf = add_box(world, 21.9f, 5.5f, 1.6f, 0.2f, 1);
    opx_joint_get(world, opx_joint_weld(world, wall, shelf))->breakForce = 150;
    add_box(world, 21.7f, 5.0f, CRATE, CRATE, 1);
}

void crates_reset(Crates* c, OpxiumEngine* engine) {
    OPXPhysicsWorld* world = &engine->physics;
    for (uint32_t id = 0; id < world->bodyCount; id++) opx_body_destroy(world, id);   // their joints go along
    for (int i = 0; i < BALL_COUNT; i++) c->balls[i] = OPX_INVALID_BODY;
    c->thrown = 0;
    c->car = c->motors[0] = c->motors[1] = OPX_INVALID_BODY;
    if (c->machines) build_machines(c, world);
    else build_piles(world);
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

void crates_update(Crates* c, OpxiumEngine* engine, bool machines, bool mouseFree) {
    OPXCamera* cam = &engine->camera;
    cam->projection = OPX_PROJ_FLAT;
    cam->zoom       = cam->viewH / VIEW_H;
    cam->position   = vec2(cam->viewW / cam->zoom / 2, VIEW_H / 2);
    c->aim = opx_camera_screen_to_world(cam, engine->input.mouse, 0);

    if (opx_action_pressed(&engine->input, "regenerate") || machines != c->machines) {
        c->machines = machines;
        crates_reset(c, engine);
    }
    // The wheels' motors are strong enough to drive, and brake when nothing is pressed
    for (int i = 0; i < 2; i++)
        opx_joint_set_motor(&engine->physics, c->motors[i], opx_axis(&engine->input, "move_x") * 18, 12);
    if (mouseFree && opx_action_pressed(&engine->input, "throw")) throw_ball(c, &engine->physics);

    Vec2 from = hand(), far = vec2_add(from, vec2_scale(vec2_norm(vec2_sub(c->aim, from)), 60));
    c->blocked = opx_physics_raycast(&engine->physics, vec3(from.x, from.y, 0), vec3(far.x, far.y, 0), OPX_INVALID_BODY, &c->hit);
    if (!c->blocked) c->hit.point = vec3(far.x, far.y, 0);
}

// The renderer draws rectangles, so any other shape is filled with thin strips
static void draw_hull(OpxiumEngine* engine, const OPXRigidBody* b, const OPXCollider* shape, const uint8_t color[3]) {
    const OPXHull* h = shape->hull;
    Vec2 p[OPX_HULL_MAX_POINTS];
    float top = INFINITY, bottom = -INFINITY, strip = 2 / engine->camera.zoom;
    for (int i = 0; i < h->pointCount; i++) {
        Vec3 at = vec3_add(b->position, quat_rotate(b->rotation, vec3_add(h->points[i], shape->offset)));
        p[i]   = vec2(at.x, at.y);
        top    = fminf(top, at.y);
        bottom = fmaxf(bottom, at.y);
    }
    for (float y = top; y < bottom; y += strip) {
        float from = INFINITY, to = -INFINITY, middle = fminf(y + strip / 2, (y + bottom) / 2);
        for (int e = 0; e < h->edgeCount; e++) {   // where do the edges cross this height?
            Vec2 u = p[h->edges[e].from], v = p[h->edges[e].to];
            if ((u.y < middle) == (v.y < middle)) continue;
            float x = u.x + (v.x - u.x) * (middle - u.y) / (v.y - u.y);
            from = fminf(from, x);
            to   = fmaxf(to, x);
        }
        if (from < to) draw_world_rect(engine, from, y, to - from, fminf(strip, bottom - y), color, OPX_LAYER_OBJECTS);
    }
}

static void draw_box(OpxiumEngine* engine, Vec3 at, float angle, float w, float h, const uint8_t color[3]) {
    OPXSpriteDraw s = opx_sprite(engine->sprites.whiteTexture, 0, 0);
    s.src      = (OPXRect){0, 0, 1, 1};
    s.pos      = opx_camera_world_to_screen(&engine->camera, at);
    s.size     = vec2_scale(vec2(w, h), engine->camera.zoom);
    s.origin   = vec2(0.5f, 0.5f);
    s.rotation = angle;
    s.layer    = OPX_LAYER_OBJECTS;
    for (int k = 0; k < 3; k++) s.color[k] = color[k];
    opx_sprite_draw(&engine->sprites, &s);
}

static void draw_round(OpxiumEngine* engine, Vec3 at, float radius, const uint8_t color[3]) {
    float strip = 2 / engine->camera.zoom;
    for (float y = -radius; y < radius; y += strip) {
        float high = fminf(strip, radius - y), middle = y + high / 2, half = sqrtf(radius * radius - middle * middle);
        draw_world_rect(engine, at.x - half, at.y + y, 2 * half, high, color, OPX_LAYER_OBJECTS);
    }
}

static void draw_collider(OpxiumEngine* engine, const OPXRigidBody* b, const OPXCollider* shape) {
    static const uint8_t ball[3] = {120, 170, 250}, spot[3] = {190, 215, 255}, steel[3] = {160, 170, 190}, gem[3] = {120, 200, 150};
    Vec3  at    = vec3_add(b->position, quat_rotate(b->rotation, shape->offset)), half = shape->aabb.halfExtents;
    float angle = 2 * atan2f(b->rotation.z, b->rotation.w);
    bool  box   = shape->type == OPX_COLLIDER_BOX || shape->type == OPX_COLLIDER_AABB;
    const uint8_t* base = shape->type == OPX_COLLIDER_SPHERE ? ball : shape->type == OPX_COLLIDER_CAPSULE ? steel
                        : shape->type == OPX_COLLIDER_HULL ? gem : b->isStatic ? STONE : half.x > 1 ? PLANK : WOOD;
    uint8_t color[3], edge[3];
    for (int k = 0; k < 3; k++) {
        color[k] = (uint8_t)(base[k] * (b->asleep ? 0.75f : 1.0f));   // asleep is darker
        edge[k]  = (uint8_t)(color[k] * 0.7f);
    }
    if (box) {
        float inset = fminf(0.06f, 0.4f * half.y);
        draw_box(engine, at, angle, 2 * half.x, 2 * half.y, edge);
        draw_box(engine, at, angle, 2 * (half.x - inset), 2 * (half.y - inset), color);
    } else if (shape->type == OPX_COLLIDER_SPHERE) {   // a spot off centre shows it rolling
        draw_round(engine, at, shape->sphere.radius, color);
        Vec3 mark = vec3_add(at, quat_rotate(b->rotation, vec3(shape->sphere.radius * 0.5f, 0, 0)));
        draw_world_rect(engine, mark.x - 0.06f, mark.y - 0.06f, 0.12f, 0.12f, spot, OPX_LAYER_OBJECTS);
    } else if (shape->type == OPX_COLLIDER_CAPSULE) {
        float radius = shape->capsule.radius;
        Vec3 reach = quat_rotate(b->rotation, vec3(0, shape->capsule.halfLength, 0));
        draw_box(engine, at, angle, 2 * radius, 2 * shape->capsule.halfLength, color);
        draw_round(engine, vec3_add(at, reach), radius, color);
        draw_round(engine, vec3_sub(at, reach), radius, color);
    } else {
        draw_hull(engine, b, shape, color);
    }
}

void crates_draw(Crates* c, OpxiumEngine* engine) {
    static const uint8_t aim[3] = {200, 70, 90}, spark[3] = {255, 200, 200}, spring[3] = {230, 200, 110};
    const OPXPhysicsWorld* world = &engine->physics;
    for (uint32_t i = 0; i < world->jointCount; i++) {
        if (!world->joints[i].active || world->joints[i].type != OPX_JOINT_DISTANCE) continue;
        Vec3 a, b;
        opx_joint_points(world, i, &a, &b);
        draw_world_line(engine, vec2(a.x, a.y), vec2(b.x, b.y), spring);
    }
    for (uint32_t i = 0; i < world->colliderCount; i++)
        if (world->colliders[i].active) draw_collider(engine, &world->bodies[world->colliders[i].body], &world->colliders[i]);

    Vec2 to = vec2(c->hit.point.x, c->hit.point.y);
    draw_world_line(engine, hand(), to, aim);
    if (c->blocked) draw_world_rect(engine, to.x - 0.08f, to.y - 0.08f, 0.16f, 0.16f, spark, OPX_LAYER_OVERLAY);
}
