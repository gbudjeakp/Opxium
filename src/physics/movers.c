#include "opxium/movers.h"
#include <math.h>
#include <string.h>

// ── Projectiles ───────────────────────────────────────────────────────────────

OPXProjectile opx_projectile_bullet(Vec2 position, Vec2 velocity, float radius) {
    return (OPXProjectile){.position = position, .velocity = velocity, .radius = radius, .dieOnHit = true, .alive = true};
}

OPXProjectile opx_projectile_ball(Vec2 position, Vec2 velocity, float radius, float gravity, float bounce) {
    return (OPXProjectile){.position = position, .velocity = velocity, .radius = radius, .gravity = gravity,
                           .bounce = bounce, .friction = 0.2f, .alive = true};
}

static bool box_free(const OPXTilemap* map, Vec2 at, float r) {
    int x0 = (int)floorf((at.x - r) / map->tileSize), x1 = (int)floorf((at.x + r - 1e-4f) / map->tileSize);
    int y0 = (int)floorf((at.y - r) / map->tileSize), y1 = (int)floorf((at.y + r - 1e-4f) / map->tileSize);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            if (opx_tilemap_is_blocked(map, x, y)) return false;
    return true;
}

// Falling onto the top of a one-way tile from above it
static bool lands_on_oneway(const OPXTilemap* map, Vec2 from, Vec2 to, float r) {
    float bottomBefore = from.y + r, bottomAfter = to.y + r;
    int row = (int)floorf(bottomAfter / map->tileSize);
    float top = (float)row * map->tileSize;
    if (bottomBefore > top + 1e-3f || bottomAfter < top) return false;
    int x0 = (int)floorf((to.x - r) / map->tileSize), x1 = (int)floorf((to.x + r - 1e-4f) / map->tileSize);
    for (int x = x0; x <= x1; x++) {
        const OPXTile* t = opx_tilemap_at(map, x, row);
        if (t && (t->flags & OPX_TILE_ONEWAY)) return true;
    }
    return false;
}

static void kill(OPXProjectile* p) {
    p->alive = false;
    p->velocity = vec2_zero();
}

// A wall was hit along one axis: bounce, or stop and die
static void bounce_off(OPXProjectile* p, Vec2 normal) {
    p->hit = true;
    p->hitNormal = normal;
    if (p->dieOnHit) { kill(p); return; }
    p->bounces++;
    if (p->maxBounces > 0 && p->bounces > p->maxBounces) { kill(p); return; }
    float keep = 1.0f - opx_clamp01(p->friction);
    if (normal.x != 0.0f) { p->velocity.x = -p->velocity.x * p->bounce; p->velocity.y *= keep; }
    else                  { p->velocity.y = -p->velocity.y * p->bounce; p->velocity.x *= keep; }
}

bool opx_projectile_step(const OPXTilemap* map, OPXProjectile* p, float dt) {
    p->hit = false;
    if (!p->alive || dt <= 0.0f) return p->alive;
    p->age += dt;
    if (p->lifetime > 0.0f && p->age >= p->lifetime) { kill(p); return false; }

    if (!p->resting) p->velocity.y += p->gravity * dt;
    if (p->drag > 0.0f) p->velocity = vec2_scale(p->velocity, powf(1.0f - opx_clamp01(p->drag), dt));

    if (!map) {
        p->position = vec2_add(p->position, vec2_scale(p->velocity, dt));
        return true;
    }

    // Small enough steps that it cannot jump over a tile
    float stepLength = fmaxf(fminf(p->radius, map->tileSize * 0.5f), 0.5f);
    float travel = vec2_len(p->velocity) * dt;
    int steps = (int)ceilf(travel / stepLength);
    if (steps < 1) steps = 1;
    if (steps > 64) steps = 64;
    float h = dt / (float)steps;

    for (int i = 0; i < steps && p->alive; i++) {
        Vec2 next = vec2(p->position.x + p->velocity.x * h, p->position.y);
        if (box_free(map, next, p->radius)) p->position = next;
        else bounce_off(p, vec2(p->velocity.x > 0.0f ? -1.0f : 1.0f, 0));
        if (!p->alive) break;

        next = vec2(p->position.x, p->position.y + p->velocity.y * h);
        bool falling = p->velocity.y > 0.0f;
        bool blocked = !box_free(map, next, p->radius) ||
                       (falling && p->onewayFloors && lands_on_oneway(map, p->position, next, p->radius));
        if (!blocked) { p->position = next; continue; }
        float speed = fabsf(p->velocity.y);
        bounce_off(p, vec2(0, falling ? -1.0f : 1.0f));
        // Too slow to bounce: it lies on the floor from now on
        if (p->alive && falling && speed * p->bounce < fmaxf(p->gravity, 1.0f) * 0.05f) {
            p->velocity.y = 0.0f;
            p->resting = p->gravity > 0.0f;
        }
    }

    if (p->resting) {
        // Still on the ground? Otherwise it falls again (rolled off an edge)
        Vec2 below = vec2(p->position.x, p->position.y + 0.5f);
        bool supported = !box_free(map, below, p->radius) ||
                         (p->onewayFloors && lands_on_oneway(map, p->position, below, p->radius));
        if (!supported) p->resting = false;
        else p->velocity.x = opx_approach(p->velocity.x, 0.0f, p->gravity * opx_clamp01(p->friction) * dt);
    }
    return p->alive;
}

// ── Top-down mover ────────────────────────────────────────────────────────────

OPXMover opx_mover_make(Vec2 position, Vec2 halfExtents, float maxSpeed) {
    return (OPXMover){.position = position, .halfExtents = halfExtents, .maxSpeed = maxSpeed,
                      .acceleration = maxSpeed * 10.0f, .friction = maxSpeed * 12.0f,
                      .stepHeight = OPX_NO_STEP_LIMIT, .pushDecay = 8.0f, .facing = {{0, 1}}};
}

void opx_mover_step(const OPXTilemap* map, OPXMover* m, Vec2 direction, float dt) {
    if (dt <= 0.0f) return;
    direction = vec2_clamp_len(direction, 1.0f);
    Vec2 wanted = vec2_scale(direction, m->maxSpeed);
    bool going = vec2_len_sq(direction) > 1e-6f;

    float rate = going ? m->acceleration : m->friction;
    m->velocity = rate > 0.0f ? vec2_move_towards(m->velocity, wanted, rate * dt) : wanted;

    Vec2 total = vec2_add(m->velocity, m->push);
    if (m->dashTime > 0.0f) {
        total = vec2_add(m->dashVelocity, m->push);
        m->dashTime -= dt;
    }
    m->push = vec2_scale(m->push, expf(-m->pushDecay * dt));
    if (vec2_len_sq(m->push) < 0.01f) m->push = vec2_zero();

    Vec2 delta = vec2_scale(total, dt);
    Vec2 before = m->position;
    if (map) {
        OPXTile* under = opx_tilemap_at_world(map, m->position);
        float ground = under ? (float)under->height : 0.0f;
        m->position = opx_tilemap_move_box(map, m->position, m->halfExtents, delta, ground, m->stepHeight);
    } else {
        m->position = vec2_add(m->position, delta);
    }
    Vec2 moved = vec2_sub(m->position, before);
    m->hitWall = fabsf(moved.x - delta.x) > 1e-3f || fabsf(moved.y - delta.y) > 1e-3f;
    if (m->hitWall) {   // what was lost to the wall is lost from the speed too, so it does not stick
        if (fabsf(moved.x - delta.x) > 1e-3f) m->velocity.x = 0.0f;
        if (fabsf(moved.y - delta.y) > 1e-3f) m->velocity.y = 0.0f;
    }
    m->moving = vec2_len_sq(moved) > 1e-8f;
    if (going) m->facing = vec2_norm(direction);
}

void opx_mover_dash(OPXMover* m, Vec2 direction, float speed, float seconds) {
    Vec2 d = vec2_len_sq(direction) > 1e-6f ? vec2_norm(direction) : m->facing;
    m->dashVelocity = vec2_scale(d, speed);
    m->dashTime = seconds;
}

bool opx_mover_dashing(const OPXMover* m) { return m->dashTime > 0.0f; }

void opx_mover_knockback(OPXMover* m, Vec2 velocity) { m->push = vec2_add(m->push, velocity); }

// ── Areas ─────────────────────────────────────────────────────────────────────

OPXArea opx_area_rect(OPXRect rect) {
    return (OPXArea){.shape = opx_shape_box(vec2(rect.w * 0.5f, rect.h * 0.5f)), .position = opx_rect_center(rect)};
}

OPXArea opx_area_circle(Vec2 center, float radius) {
    return (OPXArea){.shape = opx_shape_circle(radius), .position = center};
}

bool opx_area_update(OPXArea* area, OPXShape2D who, Vec2 position, float dt) {
    bool now = opx_shapes_touch(area->shape, area->position, who, position);
    area->entered = now && !area->inside;
    area->exited  = !now && area->inside;
    area->inside  = now;
    area->time    = now ? area->time + dt : 0.0f;
    return now;
}

// ── Keeping things apart ──────────────────────────────────────────────────────

bool opx_push_out(OPXShape2D a, Vec2* positionA, OPXShape2D b, Vec2 positionB) {
    OPXContact2D c;
    if (!opx_shapes_contact(a, *positionA, b, positionB, &c)) return false;
    *positionA = vec2_add(*positionA, vec2_scale(c.normal, c.depth));
    return true;
}

bool opx_push_apart(OPXShape2D a, Vec2* positionA, OPXShape2D b, Vec2* positionB) {
    OPXContact2D c;
    if (!opx_shapes_contact(a, *positionA, b, *positionB, &c)) return false;
    Vec2 half = vec2_scale(c.normal, c.depth * 0.5f);
    *positionA = vec2_add(*positionA, half);
    *positionB = vec2_sub(*positionB, half);
    return true;
}

void opx_separate_all(OPXShape2D shape, Vec2* positions, int count) {
    for (int pass = 0; pass < 2; pass++)
        for (int i = 0; i < count; i++)
            for (int j = i + 1; j < count; j++) {
                if (vec2_near(positions[i], positions[j], 1e-5f))   // the same spot: no way to tell apart
                    positions[j] = vec2_add(positions[j], vec2_scale(vec2_from_angle((float)j * 2.4f), 0.01f));
                opx_push_apart(shape, &positions[i], shape, &positions[j]);
            }
}

// ── Rigid bodies on a tilemap ─────────────────────────────────────────────────

Vec2 opx_physics_from_map(const OPXTilemap* map, Vec2 p, float metresPerTile) {
    float k = metresPerTile / map->tileSize;
    return vec2(p.x * k, -p.y * k);
}

Vec2 opx_physics_to_map(const OPXTilemap* map, Vec2 p, float metresPerTile) {
    float k = map->tileSize / metresPerTile;
    return vec2(p.x * k, -p.y * k);
}

int opx_physics_add_tilemap(OPXPhysicsWorld* world, const OPXTilemap* map, float metresPerTile) {
    int made = 0;
    for (int y = 0; y < map->height; y++) {
        int x = 0;
        while (x < map->width) {
            if (!(map->tiles[y * map->width + x].flags & OPX_TILE_BLOCKED)) { x++; continue; }
            int start = x;
            while (x < map->width && (map->tiles[y * map->width + x].flags & OPX_TILE_BLOCKED)) x++;
            Vec2 centre = vec2(((float)start + (float)x) * 0.5f * map->tileSize, ((float)y + 0.5f) * map->tileSize);
            Vec2 size = vec2((float)(x - start) * metresPerTile, metresPerTile);
            if (opx_physics_box2d(world, opx_physics_from_map(map, centre, metresPerTile), size, 0) != OPX_INVALID_BODY) made++;
        }
    }
    return made;
}
