#include "opxium/body25.h"
#include <math.h>

#define FOOTPRINT_EPS 0.001f
#define HEIGHT_EPS    0.001f
#define LADDER_TIME   0.25f
#define LADDER_REACH  0.05f   // a ladder this close, in tiles, can be held
#define EDGE_SLACK    0.01f   // part of a tile by which being on a platform is not taken too exactly

// Everything a body can touch during one step
typedef struct {
    const OPXTilemap*          map;
    const OPXMovingPlatform25* platforms;
    int                        platformCount;
} Level;

OPXBody25Config opx_body25_default_config(void) {
    OPXBody25Config cfg = {24.0f, 30.0f, 0.6f, 4.0f};
    return cfg;
}

OPXBody25 opx_body25_make(Vec2 position, float z, Vec2 halfExtents) {
    OPXBody25 body = {0};
    body.position   = position;
    body.z          = z;
    body.halfExtents = halfExtents;
    return body;
}

bool opx_body25_jump(OPXBody25* body, const OPXBody25Config* cfg, float heightLevels) {
    if ((!body->grounded && !body->climbing) || heightLevels <= 0.0f || cfg->gravity <= 0.0f) return false;
    // From v^2 = 2 * g * h
    body->vz       = sqrtf(2.0f * cfg->gravity * heightLevels);
    body->grounded = false;
    if (body->climbing) body->ladderTimer = LADDER_TIME;
    body->climbing = false;
    return true;
}

float opx_body25_ground_height(const OPXTilemap* map, const OPXBody25* body) {
    int x0 = (int)floorf((body->position.x - body->halfExtents.x) / map->tileSize);
    int x1 = (int)floorf((body->position.x + body->halfExtents.x - FOOTPRINT_EPS) / map->tileSize);
    int y0 = (int)floorf((body->position.y - body->halfExtents.y) / map->tileSize);
    int y1 = (int)floorf((body->position.y + body->halfExtents.y - FOOTPRINT_EPS) / map->tileSize);

    float highest = 0.0f;
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const OPXTile* t = opx_tilemap_at(map, x, y);
            if (t && (float)t->height > highest) highest = (float)t->height;
        }
    }
    return highest;
}

// ── Moving platforms ──────────────────────────────────────────────────────────

OPXMovingPlatform25 opx_moving_platform25_make(Vec3 from, Vec3 to, Vec2 halfExtents, float tripTime) {
    OPXMovingPlatform25 p = {0};
    p.position    = vec2(from.x, from.y);
    p.z           = from.z;
    p.from        = from;
    p.to          = to;
    p.halfExtents = halfExtents;
    p.tripTime    = tripTime;
    p.waitTime    = 1.0f;
    return p;
}

void opx_moving_platform25_step(OPXMovingPlatform25* p, float dt) {
    p->moved = vec3_zero();
    if (dt <= 0.0f || p->tripTime <= 0.0f) return;
    if (p->waiting > 0.0f) { p->waiting -= dt; return; }

    p->along += (p->returning ? -dt : dt) / p->tripTime;
    if (p->along >= 1.0f || p->along <= 0.0f) {
        p->along     = p->along >= 1.0f ? 1.0f : 0.0f;
        p->returning = p->along == 1.0f;
        p->waiting   = p->waitTime;
    }
    Vec3 next = vec3_lerp(p->from, p->to, p->along);
    p->moved    = vec3_sub(next, vec3(p->position.x, p->position.y, p->z));
    p->position = vec2(next.x, next.y);
    p->z        = next.z;
}

static bool over_platform(const OPXMovingPlatform25* p, Vec2 position, Vec2 halfExtents) {
    return fabsf(position.x - p->position.x) < p->halfExtents.x + halfExtents.x &&
           fabsf(position.y - p->position.y) < p->halfExtents.y + halfExtents.y;
}

// ── Moving sideways ───────────────────────────────────────────────────────────

static bool over_blocked(const OPXTilemap* map, Vec2 position) {
    OPXTileCoord c = opx_tilemap_world_to_tile(map, position);
    return opx_tilemap_is_blocked(map, c.x, c.y);
}

// May the footprint be over blocked tiles here? Yes if the middle of the body is over a platform
// it can reach, or if it is on land and the rest of the body is getting on or off one.
static const OPXMovingPlatform25* bridge_at(const Level* level, const OPXBody25* b, Vec2 pos, float reach, float slack) {
    const float eps = slack * level->map->tileSize;
    for (int i = 0; i < level->platformCount; i++) {
        const OPXMovingPlatform25* p = &level->platforms[i];
        if (p->z > reach) continue;
        if (over_platform(p, pos, vec2(eps, eps))) return p;
        if (over_platform(p, pos, b->halfExtents) && !over_blocked(level->map, pos)) return p;
    }
    return NULL;
}

static bool can_be_at(const Level* level, const OPXBody25* b, Vec2 pos, float stepHeight, float slack) {
    const float ts = level->map->tileSize, reach = b->z + stepHeight;
    int x0 = (int)floorf((pos.x - b->halfExtents.x) / ts), x1 = (int)floorf((pos.x + b->halfExtents.x - FOOTPRINT_EPS) / ts);
    int y0 = (int)floorf((pos.y - b->halfExtents.y) / ts), y1 = (int)floorf((pos.y + b->halfExtents.y - FOOTPRINT_EPS) / ts);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const OPXTile* t = opx_tilemap_at(level->map, x, y);
            if (!t || (float)t->height > reach) return false;
            if ((t->flags & OPX_TILE_BLOCKED) && !bridge_at(level, b, pos, reach, slack)) return false;
        }
    }
    return true;
}

static void move_sideways(const Level* level, OPXBody25* b, Vec2 delta, float stepHeight, float slack) {
    if (level->platformCount == 0) {
        b->position = opx_tilemap_move_box(level->map, b->position, b->halfExtents, delta, b->z, stepHeight);
        return;
    }
    // One axis at a time, so the body slides along whatever stops it
    for (int axis = 0; axis < 2; axis++) {
        Vec2 step = vec2(axis == 0 ? delta.x : 0.0f, axis == 1 ? delta.y : 0.0f);
        int pieces = (int)ceilf(fabsf(step.v[axis]) / (0.25f * level->map->tileSize));
        step = vec2_scale(step, pieces > 0 ? 1.0f / (float)pieces : 0.0f);
        for (int i = 0; i < pieces; i++) {
            Vec2 next = vec2_add(b->position, step);
            if (can_be_at(level, b, next, stepHeight, slack)) { b->position = next; continue; }
            if (!can_be_at(level, b, b->position, stepHeight, slack)) {
                // Left standing half over the water by a platform that went away: back onto land is fine
                b->position = opx_tilemap_move_box(level->map, b->position, b->halfExtents, step, b->z, stepHeight);
                continue;
            }
            float fits = 0.0f, part = 0.5f;   // go as far as possible
            for (int k = 0; k < 10; k++, part *= 0.5f)
                if (can_be_at(level, b, vec2_add(b->position, vec2_scale(step, fits + part)), stepHeight, slack))
                    fits += part;
            b->position = vec2_add(b->position, vec2_scale(step, fits));
            break;
        }
    }
}

// Being carried along adds a rounding error each step. A body right at the edge must not creep over
// it that way, or it would be left behind in the water.
static void settle_on_edge(const OPXTilemap* map, OPXBody25* b, const OPXMovingPlatform25* p) {
    float slack = EDGE_SLACK * map->tileSize;
    if (!over_platform(p, b->position, vec2(4.0f * slack, 4.0f * slack))) return;
    for (int axis = 0; axis < 2; axis++) {
        float reach = p->halfExtents.v[axis] + 0.9f * slack, off = b->position.v[axis] - p->position.v[axis];
        if (fabsf(off) > reach) b->position.v[axis] = p->position.v[axis] + copysignf(reach, off);
    }
}

// ── Ladders ───────────────────────────────────────────────────────────────────

// North, south, east or west: whichever is nearest to the direction of `v`
static Vec2 main_direction(Vec2 v) {
    if (fabsf(v.x) >= fabsf(v.y)) return vec2(v.x > 0.0f ? 1.0f : (v.x < 0.0f ? -1.0f : 0.0f), 0);
    return vec2(0, v.y > 0.0f ? 1.0f : -1.0f);
}

// The ladder tile right next to the body in this direction, or NULL
static const OPXTile* ladder_towards(const OPXTilemap* map, const OPXBody25* b, Vec2 dir) {
    if (dir.x == 0.0f && dir.y == 0.0f) return NULL;
    float reach = LADDER_REACH * map->tileSize;
    OPXTileCoord c = opx_tilemap_world_to_tile(map, vec2(b->position.x + dir.x * (b->halfExtents.x + reach),
                                                         b->position.y + dir.y * (b->halfExtents.y + reach)));
    const OPXTile* t = opx_tilemap_at(map, c.x, c.y);
    return t && (t->flags & OPX_TILE_LADDER) && !(t->flags & OPX_TILE_BLOCKED) ? t : NULL;
}

static void grab_ladder(OPXBody25* b, Vec2 dir) {
    b->climbing = true;
    b->ladder   = dir;
    b->grounded = false;
    b->vz       = 0.0f;
    b->platform = NULL;
}

static void climb(const Level* level, OPXBody25* b, const OPXBody25Config* cfg, float dt) {
    const OPXTile* tile = ladder_towards(level->map, b, b->ladder);
    if (!tile) { b->climbing = false; return; }

    float speed = vec2_len(b->velocity);
    float up = speed > 0.0f ? vec2_dot(b->velocity, b->ladder) / speed : 0.0f;
    b->vz = up * cfg->climbSpeed;
    b->z += b->vz * dt;

    float top = (float)tile->height, ground = opx_body25_ground_height(level->map, b);
    if (b->vz > 0.0f && b->z >= top) {
        // Over the edge. One small step forward puts the feet on the tile.
        b->z = top;
        Vec2 was = b->position, step = vec2_scale(b->ladder, 2.0f * LADDER_REACH * level->map->tileSize);
        b->position = opx_tilemap_move_box(level->map, was, b->halfExtents, step, b->z, cfg->stepHeight);
        if (opx_body25_ground_height(level->map, b) < top) { b->position = was; return; }   // something is in the way
        b->climbing = false;
        b->grounded = true;
        b->vz       = 0.0f;
    } else if (b->vz < 0.0f && b->z <= ground) {
        b->z        = ground;
        b->climbing = false;
        b->grounded = true;
        b->vz       = 0.0f;
    }
}

// ── One step ──────────────────────────────────────────────────────────────────

void opx_body25_step(const OPXTilemap* map, OPXBody25* body, const OPXBody25Config* cfg, float dt) {
    opx_body25_step_on(map, body, cfg, NULL, 0, dt);
}

// What holds the body up: the ground, or a platform that its feet can reach
static float find_support(const Level* level, const OPXBody25* b, float reach, const OPXMovingPlatform25** platform) {
    float support = opx_body25_ground_height(level->map, b);
    *platform = NULL;
    for (int i = 0; i < level->platformCount; i++) {
        const OPXMovingPlatform25* p = &level->platforms[i];
        // It may have just risen past the feet, so compare with where it was too
        if (p->z - fmaxf(p->moved.z, 0.0f) > reach + HEIGHT_EPS || !over_platform(p, b->position, b->halfExtents)) continue;
        // Level with the ground, as at a landing: it depends on where the middle of the body is
        // (a little more slack than when walking, so that rounding never lets go of a body at the edge)
        float slack = 2.0f * EDGE_SLACK * level->map->tileSize;
        bool middle = over_platform(p, b->position, vec2(slack, slack));
        if (p->z > support + HEIGHT_EPS || (middle && p->z > support - HEIGHT_EPS)) {
            support = p->z;
            *platform = p;
        }
    }
    return support;
}

void opx_body25_step_on(const OPXTilemap* map, OPXBody25* body, const OPXBody25Config* cfg,
                        const OPXMovingPlatform25* platforms, int platformCount, float dt) {
    if (dt <= 0.0f) return;
    const Level level = {map, platforms, platforms ? platformCount : 0};
    const bool wasGrounded = body->grounded;
    body->justLanded = false;
    if (body->ladderTimer > 0.0f) body->ladderTimer -= dt;

    if (body->climbing) {
        climb(&level, body, cfg, dt);
        return;
    }

    // Go along with the platform underfoot. Jumping on one keeps the body over it.
    bool riding = false;
    for (int i = 0; i < level.platformCount && !riding; i++) {
        if (body->platform != &platforms[i]) continue;
        riding = true;
        if (wasGrounded) body->z += platforms[i].moved.z;
        move_sideways(&level, body, vec2(platforms[i].moved.x, platforms[i].moved.y), cfg->stepHeight, 4.0f * EDGE_SLACK);
        settle_on_edge(map, body, &platforms[i]);
    }
    if (!riding) body->platform = NULL;

    // Sideways: tiles taller than the feet plus the step height are walls, so a jump that
    // clears a ledge can carry the body onto it
    const float standing = body->z;
    Vec2 heading = main_direction(body->velocity);
    move_sideways(&level, body, vec2_scale(body->velocity, dt), cfg->stepHeight, EDGE_SLACK);

    const OPXTile* ladder = body->ladderTimer <= 0.0f ? ladder_towards(map, body, heading) : NULL;
    if (ladder && (float)ladder->height > body->z + cfg->stepHeight) {
        grab_ladder(body, heading);
        return;
    }

    // Vertical: gravity, then land on whatever is underneath
    body->vz -= cfg->gravity * dt;
    if (body->vz < -cfg->maxFall) body->vz = -cfg->maxFall;
    body->z += body->vz * dt;

    const OPXMovingPlatform25* platform;
    float support = find_support(&level, body, wasGrounded ? standing + cfg->stepHeight : standing, &platform);
    if (body->z <= support) {
        body->z = support;
        if (body->vz < 0.0f) body->vz = 0.0f;
        body->grounded = true;
        body->justLanded = !wasGrounded;
        body->platform = platform;
    } else if (wasGrounded && body->vz <= 0.0f && body->z - support <= cfg->stepHeight) {
        // Stepping down a small ledge keeps the body on the ground instead of hopping
        body->z = support;
        body->vz = 0.0f;
        body->grounded = true;
        body->platform = platform;
    } else {
        // Walking off the top of a ladder: turn around and climb down
        Vec2 back = vec2_scale(heading, -1.0f);
        ladder = wasGrounded && body->vz <= 0.0f ? ladder_towards(map, body, back) : NULL;
        if (ladder && fabsf((float)ladder->height - standing) < HEIGHT_EPS) {
            body->z = standing;
            grab_ladder(body, back);
            return;
        }
        if (wasGrounded && body->vz <= 0.0f) body->platform = NULL;   // walked off it
        // In the air over water there has to be a platform below; stay over it until landing
        if (!body->platform && over_blocked(map, body->position))
            body->platform = bridge_at(&level, body, body->position, body->z + cfg->stepHeight, EDGE_SLACK);
        body->grounded = false;
    }
}
