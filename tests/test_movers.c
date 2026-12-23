// Unit tests for the ready-made movers: projectiles, the top-down mover, areas, keeping things
// apart, the platformer extras and rigid bodies on a tilemap
#include "opxium/movers.h"
#include "opxium/platformer.h"
#include <math.h>
#include <stdio.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

#define DT (1.0f / 60.0f)

// A 20x12 room of 16-pixel tiles with walls all round and a floor at row 10
static OPXTilemap room(void) {
    OPXTilemap map;
    opx_tilemap_create(&map, 20, 12, 16);
    opx_tilemap_outline_rect(&map, 0, 0, 20, 11, opx_tile(1, OPX_TILE_BLOCKED));
    return map;
}

static void test_bullets(void) {
    OPXTilemap map = room();
    OPXProjectile b = opx_projectile_bullet(vec2(50, 50), vec2(600, 0), 2);
    int steps = 0;
    while (opx_projectile_step(&map, &b, DT) && steps < 200) steps++;
    CHECK(!b.alive && b.hit && b.hitNormal.x == -1);        // hit the right wall
    CHECK(b.position.x < 19 * 16 && b.position.x > 17 * 16); // and stopped at it, not inside

    OPXProjectile fast = opx_projectile_bullet(vec2(50, 50), vec2(20000, 0), 1);
    opx_projectile_step(&map, &fast, DT);                    // far further than a tile in one step
    CHECK(!fast.alive && fast.position.x < 19 * 16);         // still did not pass through

    OPXProjectile old = opx_projectile_bullet(vec2(50, 50), vec2(1, 0), 2);
    old.lifetime = 0.5f;
    for (int i = 0; i < 40; i++) opx_projectile_step(&map, &old, DT);
    CHECK(!old.alive);

    OPXProjectile free = opx_projectile_bullet(vec2(0, 0), vec2(60, 0), 1);
    opx_projectile_step(NULL, &free, 1.0f);                  // no map: open space
    CHECK(free.alive && fabsf(free.position.x - 60) < 1e-3f);
    opx_tilemap_destroy(&map);
}

static void test_balls(void) {
    OPXTilemap map = room();
    OPXProjectile ball = opx_projectile_ball(vec2(100, 40), vec2(40, 0), 4, 600, 0.6f);
    int bounces = 0;
    for (int i = 0; i < 600; i++) { opx_projectile_step(&map, &ball, DT); bounces += ball.hit; }
    CHECK(ball.alive && ball.resting);
    CHECK(bounces >= 2);
    CHECK(fabsf(ball.position.y + 4 - 10 * 16) < 1.0f);      // lying on the floor
    CHECK(fabsf(ball.velocity.x) < 1e-3f);                    // and rolled to a stop

    OPXProjectile grenade = opx_projectile_ball(vec2(100, 40), vec2(0, 0), 4, 600, 0.6f);
    grenade.maxBounces = 1;
    for (int i = 0; i < 300 && grenade.alive; i++) opx_projectile_step(&map, &grenade, DT);
    CHECK(!grenade.alive && grenade.bounces == 2);

    // Lands on a one-way platform when asked to
    opx_tilemap_set(&map, 6, 5, opx_tile(2, OPX_TILE_ONEWAY));
    OPXProjectile drop = opx_projectile_ball(vec2(6 * 16 + 8, 40), vec2(0, 0), 3, 600, 0);
    drop.onewayFloors = true;
    for (int i = 0; i < 200; i++) opx_projectile_step(&map, &drop, DT);
    CHECK(drop.resting && fabsf(drop.position.y + 3 - 5 * 16) < 1.0f);
    opx_tilemap_destroy(&map);
}

static void test_mover(void) {
    OPXTilemap map = room();
    OPXMover m = opx_mover_make(vec2(100, 100), vec2(5, 5), 80);
    opx_mover_step(&map, &m, vec2(1, 0), DT);
    CHECK(m.velocity.x > 0 && m.velocity.x < 80);            // speeding up, not there yet
    for (int i = 0; i < 30; i++) opx_mover_step(&map, &m, vec2(1, 0), DT);
    CHECK(fabsf(m.velocity.x - 80) < 1e-3f && m.moving && m.facing.x == 1);

    opx_mover_step(&map, &m, vec2(1, 1), DT);                // diagonal is not faster
    CHECK(vec2_len(m.velocity) <= 80.001f);

    for (int i = 0; i < 30; i++) opx_mover_step(&map, &m, vec2(0, 0), DT);
    CHECK(vec2_len(m.velocity) < 1e-3f);                      // let go: stops

    for (int i = 0; i < 300; i++) opx_mover_step(&map, &m, vec2(1, 0), DT);
    CHECK(m.hitWall && m.position.x + 5 <= 19 * 16 + 1e-3f); // against the right wall

    OPXMover d = opx_mover_make(vec2(100, 100), vec2(5, 5), 80);
    opx_mover_dash(&d, vec2(0, -1), 300, 0.1f);
    CHECK(opx_mover_dashing(&d));
    float y = d.position.y;
    opx_mover_step(&map, &d, vec2(0, 0), DT);
    CHECK(fabsf((y - d.position.y) - 5) < 0.01f);             // 300 units a second
    for (int i = 0; i < 10; i++) opx_mover_step(&map, &d, vec2(0, 0), DT);
    CHECK(!opx_mover_dashing(&d));

    OPXMover k = opx_mover_make(vec2(100, 100), vec2(5, 5), 80);
    opx_mover_knockback(&k, vec2(200, 0));
    opx_mover_step(&map, &k, vec2(0, 0), DT);
    CHECK(k.position.x > 102);
    for (int i = 0; i < 120; i++) opx_mover_step(&map, &k, vec2(0, 0), DT);
    CHECK(k.push.x == 0);                                     // dies away

    OPXMover open = opx_mover_make(vec2(0, 0), vec2(5, 5), 60);
    open.acceleration = 0;
    opx_mover_step(NULL, &open, vec2(1, 0), 1.0f);
    CHECK(fabsf(open.position.x - 60) < 1e-3f);
    opx_tilemap_destroy(&map);
}

static void test_areas_and_crowds(void) {
    OPXArea door = opx_area_rect(opx_rect(100, 100, 20, 20));
    OPXShape2D hero = opx_shape_box(vec2(4, 4));
    CHECK(!opx_area_update(&door, hero, vec2(50, 50), DT) && !door.entered);
    CHECK(opx_area_update(&door, hero, vec2(98, 110), DT) && door.entered && door.inside);
    opx_area_update(&door, hero, vec2(110, 110), DT);
    CHECK(!door.entered && door.inside && fabsf(door.time - 2 * DT) < 1e-5f);
    opx_area_update(&door, hero, vec2(200, 200), DT);
    CHECK(door.exited && !door.inside && door.time == 0);

    OPXArea pool = opx_area_circle(vec2(0, 0), 10);
    CHECK(opx_area_update(&pool, opx_shape_circle(1), vec2(10, 0), DT));

    OPXShape2D coin = opx_shape_circle(5);
    Vec2 a = vec2(0, 0), b = vec2(6, 0);
    CHECK(opx_push_out(coin, &a, coin, b) && fabsf(a.x + 4) < 1e-4f);    // only a moves
    a = vec2(0, 0);
    CHECK(opx_push_apart(coin, &a, coin, &b) && fabsf(b.x - a.x - 10) < 1e-4f && fabsf(a.x + b.x - 6) < 1e-4f);
    CHECK(!opx_push_out(coin, &a, coin, vec2(100, 100)));

    Vec2 crowd[20];
    for (int i = 0; i < 20; i++) crowd[i] = vec2(50 + (float)(i % 3), 50 + (float)(i % 2));   // piled up
    for (int round = 0; round < 120; round++) opx_separate_all(coin, crowd, 20);
    int overlapping = 0;
    for (int i = 0; i < 20; i++)
        for (int j = i + 1; j < 20; j++) overlapping += vec2_dist(crowd[i], crowd[j]) < 9.5f;
    CHECK(overlapping == 0);
}

static void test_platformer_extras(void) {
    OPXTilemap map = room();
    OPXPlatformConfig cfg = opx_platformer_default_config(16);
    OPXPlatformBody body = opx_platformer_make(vec2(100, 100), vec2(4, 6));
    opx_platformer_run(&body, 1, 90, 600, DT);
    CHECK(fabsf(body.velocity.x - 10) < 1e-3f);
    opx_platformer_run(&body, 1, 90, 0, DT);
    CHECK(body.velocity.x == 90);
    opx_platformer_run(&body, 0, 90, 600, DT);
    CHECK(fabsf(body.velocity.x - 80) < 1e-3f);

    for (int i = 0; i < 120; i++) opx_platformer_step(&map, &body, &cfg, DT);
    CHECK(body.grounded);
    float floor = body.position.y;
    opx_platformer_bounce(&body, &cfg, 48);
    float top = floor;
    for (int i = 0; i < 120; i++) { opx_platformer_step(&map, &body, &cfg, DT); top = fminf(top, body.position.y); }
    CHECK(fabsf((floor - top) - 48) < 3);                     // rose about 48 units

    OPXPlatformBody falling = opx_platformer_make(vec2(50, 90), vec2(4, 6));
    falling.velocity.y = 100;
    CHECK(opx_platformer_stomps(&falling, vec2(52, 102), vec2(6, 6)));    // feet at 96, enemy top at 96
    CHECK(!opx_platformer_stomps(&falling, vec2(52, 92), vec2(6, 6)));    // side by side: not on top
    falling.velocity.y = -100;
    CHECK(!opx_platformer_stomps(&falling, vec2(52, 102), vec2(6, 6)));   // going up
    opx_tilemap_destroy(&map);
}

static void test_physics_on_map(void) {
    OPXTilemap map = room();
    OPXPhysicsWorld world;
    opx_physics_init(&world);
    int made = opx_physics_add_tilemap(&world, &map, 1.0f);
    CHECK(made == 2 + 9 * 2);                                 // top and bottom rows, and two sides for 9 rows

    Vec2 p = opx_physics_from_map(&map, vec2(160, 80), 1.0f);
    CHECK(fabsf(p.x - 10) < 1e-4f && fabsf(p.y + 5) < 1e-4f);
    Vec2 back = opx_physics_to_map(&map, p, 1.0f);
    CHECK(fabsf(back.x - 160) < 1e-3f && fabsf(back.y - 80) < 1e-3f);

    uint32_t crate = opx_physics_box2d(&world, p, vec2(1, 1), 1);
    uint32_t ball = opx_physics_ball2d(&world, opx_physics_from_map(&map, vec2(100, 60), 1), 0.4f, 1);
    uint32_t pill = opx_physics_capsule2d(&world, opx_physics_from_map(&map, vec2(200, 60), 1), 0.3f, 1.2f, 1);
    CHECK(crate != OPX_INVALID_BODY && ball != OPX_INVALID_BODY && pill != OPX_INVALID_BODY);
    for (int i = 0; i < 300; i++) opx_physics_step(&world, DT);
    Vec2 rest = opx_physics_to_map(&map, opx_physics_position2d(&world, crate), 1);
    CHECK(fabsf(rest.y - (10 * 16 - 8)) < 1.5f);              // sitting on the floor of row 10
    CHECK(fabsf(opx_physics_angle2d(&world, crate)) < 0.05f);
    Vec2 ballAt = opx_physics_to_map(&map, opx_physics_position2d(&world, ball), 1);
    CHECK(ballAt.y < 10 * 16 && ballAt.y > 9 * 16);
    opx_physics_destroy(&world);
    opx_tilemap_destroy(&map);
}

int main(void) {
    test_bullets();
    test_balls();
    test_mover();
    test_areas_and_crowds();
    test_platformer_extras();
    test_physics_on_map();

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
