#include "opxium/platformer.h"
#include <math.h>

#define EPS             0.001f
#define DROP_TIME       0.2f
#define MAX_SUBSTEPS    256

typedef enum { TILE_OPEN, TILE_SOLID, TILE_ONEWAY } TileKind;

// Left, right and top of the map are walls; below it is open so bodies can fall out
static TileKind tile_kind(const OPXTilemap* map, int x, int y) {
    if (x < 0 || x >= map->width || y < 0) return TILE_SOLID;
    if (y >= map->height) return TILE_OPEN;
    const OPXTile* t = &map->tiles[(size_t)y * (size_t)map->width + (size_t)x];
    if (t->flags & OPX_TILE_BLOCKED) return TILE_SOLID;
    if (t->flags & OPX_TILE_ONEWAY) return TILE_ONEWAY;
    return TILE_OPEN;
}

OPXPlatformConfig opx_platformer_default_config(float tileSize) {
    OPXPlatformConfig cfg;
    cfg.gravity        = 60.0f * tileSize;
    cfg.maxFallSpeed   = 30.0f * tileSize;
    cfg.jumpHeight     = 3.5f * tileSize;
    cfg.coyoteTime     = 0.1f;
    cfg.jumpBufferTime = 0.1f;
    cfg.jumpCutFactor  = 0.5f;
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
    if (body->velocity.y < 0.0f) body->velocity.y *= cfg->jumpCutFactor;
}

void opx_platformer_drop_down(OPXPlatformBody* body) {
    if (body->grounded) body->dropTimer = DROP_TIME;
}

bool opx_platformer_below_map(const OPXTilemap* map, const OPXPlatformBody* body) {
    return body->position.y - body->halfExtents.y > (float)map->height * map->tileSize;
}

static void move_x(const OPXTilemap* map, OPXPlatformBody* b, float dx) {
    if (dx == 0.0f) return;
    const float ts = map->tileSize;
    float nx = b->position.x + dx;
    int y0 = (int)floorf((b->position.y - b->halfExtents.y) / ts);
    int y1 = (int)floorf((b->position.y + b->halfExtents.y - EPS) / ts);

    // Only the column the leading edge moves into can be hit
    int col = dx > 0.0f ? (int)floorf((nx + b->halfExtents.x - EPS) / ts)
                        : (int)floorf((nx - b->halfExtents.x) / ts);
    for (int y = y0; y <= y1; y++) {
        if (tile_kind(map, col, y) != TILE_SOLID) continue;
        if (dx > 0.0f) { nx = (float)col * ts - b->halfExtents.x; b->hitWallRight = true; }
        else           { nx = (float)(col + 1) * ts + b->halfExtents.x; b->hitWallLeft = true; }
        b->velocity.x = 0.0f;
        break;
    }
    b->position.x = nx;
}

static void move_y(const OPXTilemap* map, OPXPlatformBody* b, float dy) {
    if (dy == 0.0f) return;
    const float ts = map->tileSize;
    float ny = b->position.y + dy;
    int x0 = (int)floorf((b->position.x - b->halfExtents.x) / ts);
    int x1 = (int)floorf((b->position.x + b->halfExtents.x - EPS) / ts);

    if (dy > 0.0f) {
        float prevBottom = b->position.y + b->halfExtents.y;
        int row = (int)floorf((ny + b->halfExtents.y - EPS) / ts);
        for (int x = x0; x <= x1; x++) {
            TileKind kind = tile_kind(map, x, row);
            bool lands = kind == TILE_SOLID ||
                         (kind == TILE_ONEWAY && b->dropTimer <= 0.0f && prevBottom <= (float)row * ts + EPS);
            if (!lands) continue;
            ny = (float)row * ts - b->halfExtents.y;
            b->velocity.y = 0.0f;
            b->grounded = true;
            break;
        }
    } else {
        int row = (int)floorf((ny - b->halfExtents.y) / ts);
        for (int x = x0; x <= x1; x++) {
            if (tile_kind(map, x, row) != TILE_SOLID) continue;
            ny = (float)(row + 1) * ts + b->halfExtents.y;
            b->velocity.y = 0.0f;
            b->hitCeiling = true;
            break;
        }
    }
    b->position.y = ny;
}

void opx_platformer_step(const OPXTilemap* map, OPXPlatformBody* body, const OPXPlatformConfig* cfg, float dt) {
    if (dt <= 0.0f) return;
    const bool wasGrounded = body->grounded;

    // Timers
    if (body->jumpBuffer > 0.0f) body->jumpBuffer -= dt;
    if (body->dropTimer > 0.0f) body->dropTimer -= dt;
    if (wasGrounded) body->coyoteTimer = cfg->coyoteTime;
    else if (body->coyoteTimer > 0.0f) body->coyoteTimer -= dt;

    // Jump: a remembered press plus ground (or the grace time just after leaving it)
    body->justJumped = false;
    if (body->jumpBuffer > 0.0f && body->coyoteTimer > 0.0f) {
        body->velocity.y = -sqrtf(2.0f * cfg->gravity * cfg->jumpHeight);
        body->coyoteTimer = 0.0f;
        body->jumpBuffer  = 0.0f;
        body->justJumped  = true;
    }

    body->velocity.y += cfg->gravity * dt;
    if (body->velocity.y > cfg->maxFallSpeed) body->velocity.y = cfg->maxFallSpeed;

    body->grounded = false;
    body->hitCeiling = body->hitWallLeft = body->hitWallRight = false;

    // Move in pieces no bigger than half a tile so nothing slips through a thin floor
    float dx = body->velocity.x * dt, dy = body->velocity.y * dt;
    float longest = fmaxf(fabsf(dx), fabsf(dy));
    int steps = (int)ceilf(longest / (0.5f * map->tileSize));
    if (steps < 1) steps = 1;
    if (steps > MAX_SUBSTEPS) steps = MAX_SUBSTEPS;
    for (int i = 0; i < steps; i++) {
        move_x(map, body, dx / (float)steps);
        move_y(map, body, dy / (float)steps);
    }
    body->justLanded = !wasGrounded && body->grounded;

    // Wall and ceiling contact is reported even on frames the body is not pushing into them
    const float ts = map->tileSize, probe = 0.01f;
    int y0 = (int)floorf((body->position.y - body->halfExtents.y) / ts);
    int y1 = (int)floorf((body->position.y + body->halfExtents.y - EPS) / ts);
    int x0 = (int)floorf((body->position.x - body->halfExtents.x) / ts);
    int x1 = (int)floorf((body->position.x + body->halfExtents.x - EPS) / ts);
    int right = (int)floorf((body->position.x + body->halfExtents.x + probe) / ts);
    int left  = (int)floorf((body->position.x - body->halfExtents.x - probe) / ts);
    int above = (int)floorf((body->position.y - body->halfExtents.y - probe) / ts);
    for (int y = y0; y <= y1; y++) {
        if (tile_kind(map, right, y) == TILE_SOLID) body->hitWallRight = true;
        if (tile_kind(map, left, y) == TILE_SOLID) body->hitWallLeft = true;
    }
    for (int x = x0; x <= x1; x++)
        if (tile_kind(map, x, above) == TILE_SOLID) body->hitCeiling = true;
}
