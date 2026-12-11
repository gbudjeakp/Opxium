#include "opxium/body25.h"
#include <math.h>

#define FOOTPRINT_EPS 0.001f

OPXBody25Config opx_body25_default_config(void) {
    OPXBody25Config cfg = {24.0f, 30.0f, 0.6f};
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
    if (!body->grounded || heightLevels <= 0.0f || cfg->gravity <= 0.0f) return false;
    // From v^2 = 2 * g * h
    body->vz       = sqrtf(2.0f * cfg->gravity * heightLevels);
    body->grounded = false;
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

void opx_body25_step(const OPXTilemap* map, OPXBody25* body, const OPXBody25Config* cfg, float dt) {
    if (dt <= 0.0f) return;
    const bool wasGrounded = body->grounded;
    body->justLanded = false;

    // Sideways: tiles taller than the feet plus the step height are walls, so a jump that
    // clears a ledge can carry the body onto it
    Vec2 delta = vec2_scale(body->velocity, dt);
    body->position = opx_tilemap_move_box(map, body->position, body->halfExtents, delta, body->z,
                                          cfg->stepHeight);

    // Vertical: gravity, then land on whatever is underneath
    body->vz -= cfg->gravity * dt;
    if (body->vz < -cfg->maxFall) body->vz = -cfg->maxFall;
    body->z += body->vz * dt;

    float support = opx_body25_ground_height(map, body);
    if (body->z <= support) {
        body->z = support;
        if (body->vz < 0.0f) body->vz = 0.0f;
        body->grounded = true;
        body->justLanded = !wasGrounded;
    } else if (wasGrounded && body->vz <= 0.0f && body->z - support <= cfg->stepHeight) {
        // Stepping down a small ledge keeps the body on the ground instead of hopping
        body->z = support;
        body->vz = 0.0f;
        body->grounded = true;
    } else {
        body->grounded = false;
    }
}
