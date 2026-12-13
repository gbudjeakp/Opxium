#include "physics_internal.h"

// ── Raycast ───────────────────────────────────────────────────────────────────

// Does the part of the ray before `limit` pass through the box?
static bool ray_meets(const OPXBounds* b, Vec3 from, Vec3 way, float limit) {
    float enter = 0.0f, leave = limit;
    for (int k = 0; k < 3; k++) {
        if (fabsf(way.v[k]) < 1e-12f) {
            if (from.v[k] < b->min.v[k] || from.v[k] > b->max.v[k]) return false;
            continue;
        }
        float t0 = (b->min.v[k] - from.v[k]) / way.v[k], t1 = (b->max.v[k] - from.v[k]) / way.v[k];
        enter = fmaxf(enter, fminf(t0, t1));
        leave = fminf(leave, fmaxf(t0, t1));
    }
    return enter <= leave + 1e-6f;
}

// Looks through one tree for something nearer than what is in `hit`
static void cast(const OPXPhysicsWorld* world, const OPXTree* tree, Vec3 from, Vec3 way, uint32_t ignoreBody,
                 float* nearest, OPXPhysicsHit* hit) {
    uint32_t stack[OPX_TREE_STACK], depth = 0;
    if (tree->nodeCount > 0) stack[depth++] = 0;
    while (depth > 0) {
        const OPXTreeNode* node = &tree->nodes[stack[--depth]];
        if (!ray_meets(&node->bounds, from, way, *nearest)) continue;
        if (node->count == 0) {
            stack[depth++] = node->first + 1;
            stack[depth++] = node->first;
            continue;
        }
        for (uint32_t k = 0; k < node->count; k++) {
            uint32_t id = tree->items[node->first + k];
            const OPXCollider* c = &world->colliders[id];
            if (c->isTrigger || c->body == ignoreBody || !ray_meets(&world->work->bounds[id], from, way, *nearest)) continue;
            OPXWorldShape shape = opx_world_shape(&world->bodies[c->body], c);
            float t;
            Vec3 normal;
            if (!opx_world_shape_ray(&shape, from, way, 0.0f, &t, &normal)) continue;
            if (t >= *nearest && hit->body != OPX_INVALID_BODY) continue;
            *nearest = t;
            *hit = (OPXPhysicsHit){c->body, id, vec3_zero(), normal, 0.0f};
        }
    }
}

bool opx_physics_raycast(OPXPhysicsWorld* world, Vec3 from, Vec3 to, uint32_t ignoreBody, OPXPhysicsHit* hit) {
    if (world->colliderCount == 0 || !opx_refresh_trees(world)) return false;
    Vec3 way = vec3_sub(to, from);
    OPXPhysicsHit found = {.body = OPX_INVALID_BODY};
    float nearest = 1.0f;
    cast(world, &world->work->moving, from, way, ignoreBody, &nearest, &found);
    cast(world, &world->work->still, from, way, ignoreBody, &nearest, &found);
    if (found.body == OPX_INVALID_BODY) return false;
    found.point    = vec3_add(from, vec3_scale(way, nearest));
    found.distance = vec3_len(way) * nearest;
    if (hit) *hit = found;
    return true;
}

// ── Fast bodies ───────────────────────────────────────────────────────────────
//
// A step moves a body in one jump, and only looks for contacts at the places it lands. A bullet
// that jumps further than it is long can skip a whole wall. So before such a body jumps, a ball
// that fits inside it is rolled along the way. Where that ball meets something the jump ends,
// and the next step finds an ordinary contact there.

#define CORE_PART 0.8f    // of the body's width. Less than all of it, so that rolling along a floor is not a hit.
#define STOP_PART 0.05f   // stay this part of the ball's size away, so that rounding cannot put it past the wall

static void stop_at(OPXPhysicsWorld* world, uint32_t id, Vec3 from, float radius, float* nearest, Vec3* carried) {
    struct OPXPhysicsWork* work = world->work;
    Vec3 way = work->solvers[id].way, to = vec3_add(from, way), skin = vec3(radius, radius, radius);
    OPXBounds path;
    for (int k = 0; k < 3; k++) {
        path.min.v[k] = fminf(from.v[k], to.v[k]);
        path.max.v[k] = fmaxf(from.v[k], to.v[k]);
    }
    path.min = vec3_sub(path.min, skin);
    path.max = vec3_add(path.max, skin);
    if (!opx_bounds_finite(&path)) return;
    for (int tree = 0; tree < 2; tree++) {
        OPXTreeWalk walk = opx_tree_walk(tree == 0 ? &work->moving : &work->still, path);
        for (uint32_t c; opx_tree_next(&walk, work->bounds, &c);) {
            const OPXCollider* other = &world->colliders[c];
            if (other->body == id || other->isTrigger || opx_bodies_joined(world, id, other->body)) continue;
            // Seen from the other body, which may be moving too
            const OPXRigidBody* b = &world->bodies[other->body];
            Vec3 otherWay = opx_body_awake(b) ? work->solvers[other->body].way : vec3_zero(), normal;
            Vec3 seen = vec3_sub(way, otherWay);
            OPXWorldShape shape = opx_world_shape(b, other);
            float t, length = vec3_len(seen);
            if (!opx_world_shape_ray(&shape, from, seen, radius, &t, &normal) || t <= 0.0f) continue;
            t = fmaxf(0.0f, t - STOP_PART * radius / length);
            if (t < *nearest) { *nearest = t; *carried = otherWay; }
        }
    }
}

void opx_stop_at_walls(OPXPhysicsWorld* world) {
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        const OPXRigidBody* b = &world->bodies[i];
        if (!opx_body_awake(b)) continue;
        Solver* s = &world->work->solvers[i];
        float jump = vec3_len(s->way), nearest = 1.0f;
        Vec3 carried = vec3_zero();
        for (uint32_t c = b->firstCollider; c != OPX_INVALID_BODY; c = world->colliders[c].next) {
            const OPXCollider* col = &world->colliders[c];
            if (col->isTrigger) continue;
            OPXWorldShape shape = opx_world_shape(b, col);
            OPXCore core = opx_world_shape_core(&shape);
            if (!(jump > core.radius * 0.5f)) continue;
            stop_at(world, i, core.end[0], core.radius * CORE_PART, &nearest, &carried);
            if (vec3_len(vec3_sub(core.end[1], core.end[0])) > 0.0f)
                stop_at(world, i, core.end[1], core.radius * CORE_PART, &nearest, &carried);
        }
        // After the hit it goes along with what it hit for the rest of the step
        if (nearest < 1.0f) s->way = vec3_add(vec3_scale(s->way, nearest), vec3_scale(carried, 1.0f - nearest));
    }
}
