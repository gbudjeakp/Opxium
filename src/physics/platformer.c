#include "opxium/platformer.h"
#include <math.h>

#define EPS             0.001f
#define DROP_TIME       0.2f
#define LADDER_TIME     0.2f
#define MAX_SUBSTEPS    256

typedef enum { TILE_OPEN, TILE_SOLID, TILE_ONEWAY, TILE_SLOPE } TileKind;

// Everything a body can touch during one step
typedef struct {
    const OPXTilemap*        map;
    const OPXMovingPlatform* platforms;
    int                      platformCount;
} Level;

static bool is_ladder(const OPXTilemap* map, int x, int y) {
    const OPXTile* t = opx_tilemap_at(map, x, y);
    return t && (t->flags & OPX_TILE_LADDER);
}

// Left, right and top of the map are walls; below it is open so bodies can fall out
static TileKind tile_kind(const OPXTilemap* map, int x, int y) {
    if (x < 0 || x >= map->width || y < 0) return TILE_SOLID;
    if (y >= map->height) return TILE_OPEN;
    const OPXTile* t = &map->tiles[(size_t)y * (size_t)map->width + (size_t)x];
    if (t->flags & OPX_TILE_BLOCKED) return TILE_SOLID;
    if (t->flags & (OPX_TILE_SLOPE_UP | OPX_TILE_SLOPE_DOWN)) return TILE_SLOPE;
    if (t->flags & OPX_TILE_ONEWAY) return TILE_ONEWAY;
    if ((t->flags & OPX_TILE_LADDER) && !is_ladder(map, x, y - 1)) return TILE_ONEWAY;   // its top
    return TILE_OPEN;
}

static int tile_index(const OPXTilemap* map, float v) { return (int)floorf(v / map->tileSize); }

OPXPlatformConfig opx_platformer_default_config(float tileSize) {
    OPXPlatformConfig cfg;
    cfg.gravity        = 60.0f * tileSize;
    cfg.maxFallSpeed   = 30.0f * tileSize;
    cfg.jumpHeight     = 3.5f * tileSize;
    cfg.coyoteTime     = 0.1f;
    cfg.jumpBufferTime = 0.1f;
    cfg.jumpCutFactor  = 0.5f;
    cfg.climbSpeed     = 5.0f * tileSize;
    return cfg;
}

OPXPlatformBody opx_platformer_make(Vec2 position, Vec2 halfExtents) {
    OPXPlatformBody body = {0};
    body.position    = position;
    body.halfExtents = halfExtents;
    return body;
}

void opx_platformer_press_jump(OPXPlatformBody* body, const OPXPlatformConfig* cfg) {
    body->jumpBuffer = cfg->jumpBufferTime;
}

void opx_platformer_release_jump(OPXPlatformBody* body, const OPXPlatformConfig* cfg) {
    if (body->velocity.y < 0.0f && !body->climbing) body->velocity.y *= cfg->jumpCutFactor;
}

void opx_platformer_drop_down(OPXPlatformBody* body) {
    if (body->grounded) body->dropTimer = DROP_TIME;
}

bool opx_platformer_below_map(const OPXTilemap* map, const OPXPlatformBody* body) {
    return body->position.y - body->halfExtents.y > (float)map->height * map->tileSize;
}

void opx_platformer_run(OPXPlatformBody* body, float direction, float speed, float acceleration, float dt) {
    float wanted = opx_clamp(direction, -1.0f, 1.0f) * speed;
    body->velocity.x = acceleration > 0.0f ? opx_approach(body->velocity.x, wanted, acceleration * dt) : wanted;
}

void opx_platformer_bounce(OPXPlatformBody* body, const OPXPlatformConfig* cfg, float height) {
    if (body->climbing) body->ladderTimer = LADDER_TIME;
    body->climbing    = false;
    body->velocity.y  = -sqrtf(2.0f * cfg->gravity * fmaxf(height, 0.0f));
    body->coyoteTimer = 0.0f;
    body->jumpBuffer  = 0.0f;
    body->justJumped  = true;
}

bool opx_platformer_stomps(const OPXPlatformBody* body, Vec2 position, Vec2 halfExtents) {
    if (body->velocity.y <= 0.0f) return false;
    float feet = body->position.y + body->halfExtents.y;
    float top  = position.y - halfExtents.y;
    bool across = fabsf(body->position.x - position.x) < body->halfExtents.x + halfExtents.x;
    return across && feet >= top && feet <= top + fmaxf(halfExtents.y, 4.0f);
}

// ── Moving platforms ──────────────────────────────────────────────────────────

OPXMovingPlatform opx_moving_platform_make(Vec2 from, Vec2 to, Vec2 halfExtents, float speed) {
    OPXMovingPlatform p = {0};
    p.position    = from;
    p.from        = from;
    p.to          = to;
    p.halfExtents = halfExtents;
    p.speed       = speed;
    p.waitTime    = 0.5f;
    return p;
}

void opx_moving_platform_step(OPXMovingPlatform* p, float dt) {
    p->moved = vec2(0, 0);
    if (dt <= 0.0f) return;
    if (p->waiting > 0.0f) { p->waiting -= dt; return; }

    Vec2  target = p->returning ? p->from : p->to;
    Vec2  way    = vec2_sub(target, p->position);
    float left   = vec2_len(way), step = p->speed * dt;
    Vec2  next   = target;
    if (left > step) {
        next = vec2_add(p->position, vec2_scale(way, step / left));
    } else {
        p->returning = !p->returning;
        p->waiting   = p->waitTime;
    }
    p->moved    = vec2_sub(next, p->position);
    p->position = next;
}

// ── Slopes ────────────────────────────────────────────────────────────────────
// A slope holds the body up by the middle of its bottom edge. That means half the body sticks into
// whatever comes next on the way up before the middle gets there, so a tile that continues where a
// slope ends must not act as a wall or a floor in that row.

// How high the ground in a tile is at its left or right side, as a part of the tile
static float side_height(const OPXTilemap* map, int col, int row, bool rightSide) {
    TileKind kind = tile_kind(map, col, row);
    if (kind == TILE_SOLID) return 1.0f;
    float left, right;
    if (kind != TILE_SLOPE || !opx_tile_slope(opx_tilemap_at(map, col, row)->flags, &left, &right)) return 0.0f;
    return rightSide ? right : left;
}

// Does the ground of the tile before this one, seen from the body, end as high as this one starts?
static bool continues_slope(const OPXTilemap* map, const OPXPlatformBody* b, int col, int row) {
    int middle = tile_index(map, b->position.x);
    if (col == middle) return false;
    int before = col > middle ? col - 1 : col + 1;
    if (tile_kind(map, before, row) != TILE_SLOPE) return false;
    return side_height(map, before, row, col > middle) >= side_height(map, col, row, col < middle) - EPS;
}

// Is the near side of the tile a wall for this body?
static bool blocks_sideways(const OPXTilemap* map, const OPXPlatformBody* b, int col, int row) {
    TileKind kind = tile_kind(map, col, row);
    if (kind != TILE_SOLID && kind != TILE_SLOPE) return false;
    if (continues_slope(map, b, col, row)) return false;
    if (kind == TILE_SOLID) return true;
    int middle = tile_index(map, b->position.x);
    if (middle == col) return false;   // already over this slope, for example walking down it
    float height = side_height(map, col, row, col < middle) * map->tileSize;
    return height > 0.0f && b->position.y + b->halfExtents.y > (float)(row + 1) * map->tileSize - height + EPS;
}

// Height of the slope surface under the middle of the body in the given row, if there is one
static bool slope_surface(const OPXTilemap* map, float x, int row, float* surface) {
    const float ts = map->tileSize;
    int col = tile_index(map, x);
    if (tile_kind(map, col, row) != TILE_SLOPE) return false;
    float left = side_height(map, col, row, false), right = side_height(map, col, row, true);
    *surface = (float)(row + 1) * ts - (left * ts + (right - left) * (x - (float)col * ts));
    return true;
}

// Lifts the body onto a slope it has sunk into, or onto the ground a slope it was on leads to.
// beforeX is where the body was before it moved. Returns whether the body was lifted.
static bool rest_on_slope(const OPXTilemap* map, OPXPlatformBody* b, float beforeX) {
    float bottom = b->position.y + b->halfExtents.y, surface;
    int row = tile_index(map, bottom - EPS);
    bool slope = slope_surface(map, b->position.x, row, &surface);
    if (!slope) {
        // A body that still rises from a jump, but slower than the slope did, is now inside the
        // tile after the slope. The ground there is the next slope up, or else the top of the tile.
        if (tile_kind(map, tile_index(map, b->position.x), row) != TILE_SOLID ||
            tile_kind(map, tile_index(map, beforeX), row) != TILE_SLOPE) return false;
        slope = slope_surface(map, b->position.x, row - 1, &surface);
        if (!slope) surface = (float)row * map->tileSize;
    }
    if (bottom < surface) return false;
    b->position.y = surface - b->halfExtents.y;
    if (b->velocity.y < 0.0f) return true;   // jumping up along the slope
    b->velocity.y = 0.0f;
    b->grounded = true;
    b->onSlope  = slope;
    b->platform = NULL;
    return true;
}

// ── Movement ──────────────────────────────────────────────────────────────────

static void move_x(const Level* level, OPXPlatformBody* b, float dx) {
    if (dx == 0.0f) return;
    const OPXTilemap* map = level->map;
    const float ts = map->tileSize;
    float nx = b->position.x + dx;
    // The margin keeps a floor or ceiling the body just touches from counting as a wall
    int y0 = tile_index(map, b->position.y - b->halfExtents.y + EPS);
    int y1 = tile_index(map, b->position.y + b->halfExtents.y - EPS);

    // Only the column the leading edge moves into can be hit
    int col = dx > 0.0f ? tile_index(map, nx + b->halfExtents.x - EPS) : tile_index(map, nx - b->halfExtents.x);
    for (int y = y0; y <= y1; y++) {
        if (!blocks_sideways(map, b, col, y)) continue;
        if (dx > 0.0f) { nx = (float)col * ts - b->halfExtents.x; b->hitWallRight = true; }
        else           { nx = (float)(col + 1) * ts + b->halfExtents.x; b->hitWallLeft = true; }
        b->velocity.x = 0.0f;
        break;
    }
    b->position.x = nx;
}

static void land(OPXPlatformBody* b, float* y, float top, const OPXMovingPlatform* platform) {
    *y = top - b->halfExtents.y;
    b->velocity.y = 0.0f;
    b->grounded = true;
    b->onSlope  = false;
    b->platform = platform;
}

static void move_y(const Level* level, OPXPlatformBody* b, float dy) {
    if (dy == 0.0f) return;
    const OPXTilemap* map = level->map;
    const float ts = map->tileSize;
    float ny = b->position.y + dy;
    int x0 = tile_index(map, b->position.x - b->halfExtents.x);
    int x1 = tile_index(map, b->position.x + b->halfExtents.x - EPS);

    if (dy > 0.0f) {
        float prevBottom = b->position.y + b->halfExtents.y;
        bool  ignoreOneWay = b->dropTimer > 0.0f || b->climbing;

        for (int i = 0; i < level->platformCount && !ignoreOneWay; i++) {
            const OPXMovingPlatform* p = &level->platforms[i];
            if (fabsf(p->position.x - b->position.x) >= p->halfExtents.x + b->halfExtents.x) continue;
            float top = p->position.y - p->halfExtents.y;
            // It may have just risen past the body's feet, so compare with where it was too
            float reach = fmaxf(top, top - p->moved.y) + EPS;
            if (prevBottom <= reach && ny + b->halfExtents.y >= top) land(b, &ny, top, p);
        }

        int row = tile_index(map, ny + b->halfExtents.y - EPS);
        for (int x = x0; x <= x1; x++) {
            TileKind kind = tile_kind(map, x, row);
            bool lands = (kind == TILE_SOLID && !continues_slope(map, b, x, row)) ||
                         (kind == TILE_ONEWAY && !ignoreOneWay && prevBottom <= (float)row * ts + EPS);
            if (!lands) continue;
            land(b, &ny, (float)row * ts, NULL);
            break;
        }
    } else {
        float prevTop = b->position.y - b->halfExtents.y;
        int row = tile_index(map, ny - b->halfExtents.y);
        float underside = (float)(row + 1) * ts;
        for (int x = x0; x <= x1; x++) {
            TileKind kind = tile_kind(map, x, row);
            bool slope = kind == TILE_SLOPE;
            if (kind != TILE_SOLID && !slope) continue;
            // Standing on a slope puts the head inside these tiles; they only stop it from below
            if ((slope || continues_slope(map, b, x, row)) && prevTop < underside - EPS) continue;
            ny = underside + b->halfExtents.y;
            b->velocity.y = 0.0f;
            b->hitCeiling = true;
            break;
        }
    }
    b->position.y = ny;
}

// Is the top of the body in solid ground?
static bool head_stuck(const OPXTilemap* map, const OPXPlatformBody* b) {
    int row = tile_index(map, b->position.y - b->halfExtents.y + EPS);
    int x1 = tile_index(map, b->position.x + b->halfExtents.x - EPS);
    for (int x = tile_index(map, b->position.x - b->halfExtents.x); x <= x1; x++)
        if (tile_kind(map, x, row) == TILE_SOLID && !continues_slope(map, b, x, row)) return true;
    return false;
}

static void move(const Level* level, OPXPlatformBody* b, float dx, float dy) {
    // In pieces no bigger than half a tile so nothing slips through a thin floor
    int steps = (int)ceilf(fmaxf(fabsf(dx), fabsf(dy)) / (0.5f * level->map->tileSize));
    if (steps < 1) steps = 1;
    if (steps > MAX_SUBSTEPS) steps = MAX_SUBSTEPS;
    for (int i = 0; i < steps; i++) {
        Vec2 before = b->position;
        move_x(level, b, dx / (float)steps);
        move_y(level, b, dy / (float)steps);
        bool lifted = rest_on_slope(level->map, b, before.x);
        if (lifted && b->position.x != before.x && head_stuck(level->map, b)) {
            // The slope goes up under a ceiling that is too low: this is as far as it gets
            if (b->position.x > before.x) b->hitWallRight = true; else b->hitWallLeft = true;
            b->position   = before;
            b->velocity.x = 0.0f;
        }
    }
}

// Walking down a slope would otherwise be a series of tiny falls
static void stick_to_slope(const OPXTilemap* map, OPXPlatformBody* b, float maxDrop, bool wasOnSlope) {
    float bottom = b->position.y + b->halfExtents.y, surface;
    int row = tile_index(map, bottom);
    for (int r = row; r <= row + 1; r++) {
        bool slope = slope_surface(map, b->position.x, r, &surface);
        if (!slope) {
            // Flat ground at the foot of the slope
            TileKind kind = tile_kind(map, tile_index(map, b->position.x), r);
            if (!wasOnSlope || (kind != TILE_SOLID && kind != TILE_ONEWAY)) continue;
            surface = (float)r * map->tileSize;
        }
        if (surface < bottom - EPS || surface - bottom > maxDrop) continue;
        b->position.y = surface - b->halfExtents.y;
        b->velocity.y = 0.0f;
        b->grounded = true;
        b->onSlope  = slope;
        return;
    }
}

// ── Ladders ───────────────────────────────────────────────────────────────────

// Is there a ladder at the body's feet (or just under them)?
static bool ladder_at_feet(const OPXTilemap* map, const OPXPlatformBody* b, float below) {
    return is_ladder(map, tile_index(map, b->position.x), tile_index(map, b->position.y + b->halfExtents.y + below));
}

static void update_climbing(const OPXTilemap* map, OPXPlatformBody* b, const OPXPlatformConfig* cfg) {
    if (b->climbing && !ladder_at_feet(map, b, -EPS) && !ladder_at_feet(map, b, EPS)) b->climbing = false;
    if (!b->climbing && b->climb != 0.0f && b->ladderTimer <= 0.0f) {
        // Going down from solid ground needs a ladder below; otherwise it must be at the feet
        bool below = b->climb > 0.0f && b->grounded;
        b->climbing = ladder_at_feet(map, b, below ? EPS : -EPS);
    }
    if (b->climbing) b->velocity.y = fmaxf(-1.0f, fminf(b->climb, 1.0f)) * cfg->climbSpeed;
}

// ── One step ──────────────────────────────────────────────────────────────────

void opx_platformer_step(const OPXTilemap* map, OPXPlatformBody* body, const OPXPlatformConfig* cfg, float dt) {
    opx_platformer_step_on(map, body, cfg, NULL, 0, dt);
}

void opx_platformer_step_on(const OPXTilemap* map, OPXPlatformBody* body, const OPXPlatformConfig* cfg,
                            const OPXMovingPlatform* platforms, int platformCount, float dt) {
    if (dt <= 0.0f) return;
    const Level level = {map, platforms, platforms ? platformCount : 0};
    const bool wasGrounded = body->grounded, wasOnSlope = body->onSlope;

    // Timers
    if (body->jumpBuffer > 0.0f) body->jumpBuffer -= dt;
    if (body->dropTimer > 0.0f) body->dropTimer -= dt;
    if (body->ladderTimer > 0.0f) body->ladderTimer -= dt;
    if (wasGrounded || body->climbing) body->coyoteTimer = cfg->coyoteTime;
    else if (body->coyoteTimer > 0.0f) body->coyoteTimer -= dt;

    body->hitCeiling = body->hitWallLeft = body->hitWallRight = false;

    // Go along with the platform underfoot first; walls still stop the body
    for (int i = 0; wasGrounded && i < level.platformCount; i++) {
        if (body->platform != &platforms[i]) continue;
        const Level tilesOnly = {map, NULL, 0};
        float runSpeed = body->velocity.x;
        move(&tilesOnly, body, platforms[i].moved.x, platforms[i].moved.y);
        body->velocity.x = runSpeed;
        break;
    }

    update_climbing(map, body, cfg);

    // Jump: a remembered press plus ground (or the grace time just after leaving it)
    body->justJumped = false;
    if (body->jumpBuffer > 0.0f && body->coyoteTimer > 0.0f) {
        if (body->climbing) body->ladderTimer = LADDER_TIME;
        body->climbing    = false;
        body->velocity.y  = -sqrtf(2.0f * cfg->gravity * cfg->jumpHeight);
        body->coyoteTimer = 0.0f;
        body->jumpBuffer  = 0.0f;
        body->justJumped  = true;
    }

    if (!body->climbing) {
        body->velocity.y += cfg->gravity * dt;
        if (body->velocity.y > cfg->maxFallSpeed) body->velocity.y = cfg->maxFallSpeed;
    }

    body->grounded = body->onSlope = false;
    body->platform = NULL;
    const bool climbingUp = body->climbing && body->velocity.y < 0.0f;
    float dx = body->velocity.x * dt;
    move(&level, body, dx, body->velocity.y * dt);

    if (climbingUp && !ladder_at_feet(map, body, -EPS)) {
        // Over the top: stop exactly on it
        int row = tile_index(map, body->position.y + body->halfExtents.y) + 1;
        body->climbing = false;
        body->velocity.y = 0.0f;
        if (is_ladder(map, tile_index(map, body->position.x), row)) {
            body->position.y = (float)row * map->tileSize - body->halfExtents.y;
            body->grounded = true;
        }
    } else if (body->grounded) {
        body->climbing = false;   // climbed down to the floor
    }

    if (wasGrounded && !body->grounded && !body->justJumped && !body->climbing && body->velocity.y >= 0.0f &&
        body->dropTimer <= 0.0f)
        stick_to_slope(map, body, fabsf(dx) + 0.05f * map->tileSize, wasOnSlope);
    body->justLanded = !wasGrounded && body->grounded;

    // Wall and ceiling contact is reported even on frames the body is not pushing into them
    const float probe = 0.01f;
    int y0 = tile_index(map, body->position.y - body->halfExtents.y + EPS);
    int y1 = tile_index(map, body->position.y + body->halfExtents.y - EPS);
    int x0 = tile_index(map, body->position.x - body->halfExtents.x);
    int x1 = tile_index(map, body->position.x + body->halfExtents.x - EPS);
    int right = tile_index(map, body->position.x + body->halfExtents.x + probe);
    int left  = tile_index(map, body->position.x - body->halfExtents.x - probe);
    int above = tile_index(map, body->position.y - body->halfExtents.y - probe);
    for (int y = y0; y <= y1; y++) {
        if (blocks_sideways(map, body, right, y)) body->hitWallRight = true;
        if (blocks_sideways(map, body, left, y)) body->hitWallLeft = true;
    }
    for (int x = x0; x <= x1; x++)
        if (tile_kind(map, x, above) == TILE_SOLID && !continues_slope(map, body, x, above)) body->hitCeiling = true;
}
