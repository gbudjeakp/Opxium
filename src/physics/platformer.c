#include "opxium/platformer.h"
#include <math.h>

#define EPS             0.001f
#define DROP_TIME       0.2f
#define LADDER_TIME     0.2f
#define MAX_SUBSTEPS    256

typedef enum { TILE_OPEN, TILE_SOLID, TILE_ONEWAY, TILE_SLOPE_UP, TILE_SLOPE_DOWN } TileKind;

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
    if (t->flags & OPX_TILE_SLOPE_UP) return TILE_SLOPE_UP;
    if (t->flags & OPX_TILE_SLOPE_DOWN) return TILE_SLOPE_DOWN;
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
// whatever is at the slope's high end before the middle gets there, so the tile next to the high
// end must not act as a wall or a floor in that row.

static bool behind_slope(const OPXTilemap* map, const OPXPlatformBody* b, int col, int row) {
    int middle = tile_index(map, b->position.x);
    if (col == middle) return false;
    return col > middle ? tile_kind(map, col - 1, row) == TILE_SLOPE_UP
                        : tile_kind(map, col + 1, row) == TILE_SLOPE_DOWN;
}

// Does the tile stop sideways movement in direction dir? Slopes are walls only at their high end.
static bool blocks_sideways(const OPXTilemap* map, const OPXPlatformBody* b, int col, int row, int dir) {
    TileKind kind = tile_kind(map, col, row);
    bool wall = kind == TILE_SOLID || (kind == TILE_SLOPE_UP && dir < 0) || (kind == TILE_SLOPE_DOWN && dir > 0);
    if (!wall || behind_slope(map, b, col, row)) return false;
    // Already over this slope, for example walking down it
    return kind == TILE_SOLID || tile_index(map, b->position.x) != col;
}

// Height of the slope surface under the middle of the body in the given row, if there is one
static bool slope_surface(const OPXTilemap* map, float x, int row, float* surface) {
    const float ts = map->tileSize;
    int col = tile_index(map, x);
    TileKind kind = tile_kind(map, col, row);
    if (kind != TILE_SLOPE_UP && kind != TILE_SLOPE_DOWN) return false;
    float across = x - (float)col * ts;
    *surface = kind == TILE_SLOPE_UP ? (float)(row + 1) * ts - across : (float)row * ts + across;
    return true;
}

// Lifts the body onto a slope it has sunk into
static void rest_on_slope(const OPXTilemap* map, OPXPlatformBody* b) {
    float bottom = b->position.y + b->halfExtents.y, surface;
    if (!slope_surface(map, b->position.x, tile_index(map, bottom - EPS), &surface) || bottom < surface) return;
    b->position.y = surface - b->halfExtents.y;
    if (b->velocity.y < 0.0f) return;   // jumping up along the slope
    b->velocity.y = 0.0f;
    b->grounded = true;
    b->onSlope  = true;
    b->platform = NULL;
}

// ── Movement ──────────────────────────────────────────────────────────────────

static void move_x(const Level* level, OPXPlatformBody* b, float dx) {
    if (dx == 0.0f) return;
    const OPXTilemap* map = level->map;
    const float ts = map->tileSize;
    float nx = b->position.x + dx;
    int y0 = tile_index(map, b->position.y - b->halfExtents.y);
    int y1 = tile_index(map, b->position.y + b->halfExtents.y - EPS);

    // Only the column the leading edge moves into can be hit
    int dir = dx > 0.0f ? 1 : -1;
    int col = dx > 0.0f ? tile_index(map, nx + b->halfExtents.x - EPS) : tile_index(map, nx - b->halfExtents.x);
    for (int y = y0; y <= y1; y++) {
        if (!blocks_sideways(map, b, col, y, dir)) continue;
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
            bool lands = (kind == TILE_SOLID && !behind_slope(map, b, x, row)) ||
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
            bool slope = kind == TILE_SLOPE_UP || kind == TILE_SLOPE_DOWN;
            if (kind != TILE_SOLID && !slope) continue;
            // Standing on a slope puts the head inside these tiles; they only stop it from below
            if ((slope || behind_slope(map, b, x, row)) && prevTop < underside - EPS) continue;
            ny = underside + b->halfExtents.y;
            b->velocity.y = 0.0f;
            b->hitCeiling = true;
            break;
        }
    }
    b->position.y = ny;
}

static void move(const Level* level, OPXPlatformBody* b, float dx, float dy) {
    // In pieces no bigger than half a tile so nothing slips through a thin floor
    int steps = (int)ceilf(fmaxf(fabsf(dx), fabsf(dy)) / (0.5f * level->map->tileSize));
    if (steps < 1) steps = 1;
    if (steps > MAX_SUBSTEPS) steps = MAX_SUBSTEPS;
    for (int i = 0; i < steps; i++) {
        move_x(level, b, dx / (float)steps);
        move_y(level, b, dy / (float)steps);
        rest_on_slope(level->map, b);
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
    int y0 = tile_index(map, body->position.y - body->halfExtents.y);
    int y1 = tile_index(map, body->position.y + body->halfExtents.y - EPS);
    int x0 = tile_index(map, body->position.x - body->halfExtents.x);
    int x1 = tile_index(map, body->position.x + body->halfExtents.x - EPS);
    int right = tile_index(map, body->position.x + body->halfExtents.x + probe);
    int left  = tile_index(map, body->position.x - body->halfExtents.x - probe);
    int above = tile_index(map, body->position.y - body->halfExtents.y - probe);
    for (int y = y0; y <= y1; y++) {
        if (blocks_sideways(map, body, right, y, 1)) body->hitWallRight = true;
        if (blocks_sideways(map, body, left, y, -1)) body->hitWallLeft = true;
    }
    for (int x = x0; x <= x1; x++)
        if (tile_kind(map, x, above) == TILE_SOLID && !behind_slope(map, body, x, above)) body->hitCeiling = true;
}
