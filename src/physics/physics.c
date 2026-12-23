#include "physics_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

bool opx_physics_reserve(void* array, uint32_t* capacity, uint32_t needed, size_t itemSize) {
    if (needed <= *capacity) return true;
    uint32_t bigger = *capacity ? *capacity : 64;
    while (bigger < needed) bigger = bigger > UINT32_MAX / 2 ? UINT32_MAX : bigger * 2;
    void* old;
    memcpy(&old, array, sizeof(old));
    void* grown = realloc(old, (size_t)bigger * itemSize);
    if (!grown) {
        fprintf(stderr, "[Opxium Physics] Out of memory\n");
        return false;
    }
    memcpy(array, &grown, sizeof(grown));
    *capacity = bigger;
    return true;
}

// ── World ─────────────────────────────────────────────────────────────────────

void opx_physics_init(OPXPhysicsWorld* world) {
    memset(world, 0, sizeof(OPXPhysicsWorld));
    world->gravity      = vec3(0.0f, OPX_GRAVITY, 0.0f);
    world->iterations   = 8;
    world->sleepSpeed   = 0.05f;
    world->freeBody     = OPX_INVALID_BODY;
    world->freeCollider = OPX_INVALID_BODY;
    world->freeJoint    = OPX_INVALID_BODY;
}

struct OPXPhysicsWork* opx_physics_work(OPXPhysicsWorld* world) {
    if (!world->work && (world->work = calloc(1, sizeof(*world->work)))) world->work->lastGravity = world->gravity;
    return world->work;
}

static void free_contacts(Contacts* list) {
    free(list->items);
    free(list->points);
}

void opx_physics_destroy(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    if (work) {
        opx_tree_free(&work->still);
        opx_tree_free(&work->moving);
        free_contacts(&work->contacts);
        free_contacts(&work->lastContacts);
        free_contacts(&work->resting);
        free(work->bounds);
        free(work->seen);
        free(work->disturbed);
        free(work->table);
        free(work->solvers);
        free(work->rows);
        free(work->blocks);
        free(work->factors);
        free(work->group);
        free(work->island);
        free(work->islandRest);
        free(work);
    }
    for (uint32_t i = 0; i < world->colliderCount; i++)
        if (world->colliders[i].active && world->colliders[i].type == OPX_COLLIDER_HULL) free((void*)world->colliders[i].hull);
    free(world->bodies);
    free(world->colliders);
    free(world->joints);
    memset(world, 0, sizeof(OPXPhysicsWorld));
    world->freeBody = world->freeCollider = world->freeJoint = OPX_INVALID_BODY;
}

// Anything that moves, adds or removes something calls this
static void trees_are_old(OPXPhysicsWorld* world) {
    if (world->work) world->work->stillReady = world->work->movingReady = false;
}

// ── Bodies ────────────────────────────────────────────────────────────────────

OPXRigidBody* opx_body_get(OPXPhysicsWorld* world, uint32_t id) {
    return id < world->bodyCount && world->bodies[id].active ? &world->bodies[id] : NULL;
}

uint32_t opx_body_create(OPXPhysicsWorld* world, Vec3 position, float mass) {
    uint32_t id = world->freeBody;
    // Contacts that are still to be reported may name a body destroyed a moment ago, so ids are
    // not used again until that is over
    if (id != OPX_INVALID_BODY && !world->reporting) {
        world->freeBody = world->bodies[id].firstCollider;
    } else {
        if (!opx_physics_reserve(&world->bodies, &world->bodyCapacity, world->bodyCount + 1, sizeof(*world->bodies)))
            return OPX_INVALID_BODY;
        id = world->bodyCount++;
    }
    OPXRigidBody* b = &world->bodies[id];
    memset(b, 0, sizeof(OPXRigidBody));
    b->position       = position;
    b->rotation       = quat_identity();
    b->mass           = mass;
    b->invMass        = (mass > 0.0f) ? 1.0f / mass : 0.0f;
    b->isStatic       = !(mass > 0.0f);
    b->useGravity     = !b->isStatic;
    b->restitution    = 0.3f;
    b->friction       = 0.5f;
    b->linearDamping  = 0.02f;
    b->angularDamping = 0.05f;
    b->moveAxes       = vec3(1, 1, 1);
    b->turnAxes       = vec3(1, 1, 1);
    b->active         = true;
    b->firstCollider  = OPX_INVALID_BODY;
    b->firstJoint     = OPX_INVALID_BODY;
    return id;
}

static void free_collider(OPXPhysicsWorld* world, uint32_t id) {
    if (world->colliders[id].type == OPX_COLLIDER_HULL) free((void*)world->colliders[id].hull);
    // Whatever gets this id next is not the same thing, even if it looks the same
    if (world->work && id < world->work->seenCount) world->work->seen[id].body = OPX_INVALID_BODY;
    world->colliders[id].active = false;
    world->colliders[id].next   = world->freeCollider;
    world->freeCollider = id;
}

void opx_body_destroy(OPXPhysicsWorld* world, uint32_t id) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b) return;
    opx_body_wake(world, id);   // and with it what it lies on or holds up
    while (b->firstJoint != OPX_INVALID_BODY) opx_joint_remove(world, b->firstJoint);
    for (uint32_t c = b->firstCollider; c != OPX_INVALID_BODY;) {
        uint32_t next = world->colliders[c].next;
        free_collider(world, c);
        c = next;
    }
    b->active = false;
    b->firstCollider = world->freeBody;   // a destroyed body uses this field for the list of free ids
    world->freeBody = id;
    trees_are_old(world);
}

void opx_body_move(OPXPhysicsWorld* world, uint32_t id, Vec3 position, Quat rotation) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b) return;
    b->position = position;
    b->rotation = rotation;
    opx_body_wake(world, id);
    trees_are_old(world);
}

void opx_body_set_2d(OPXPhysicsWorld* world, uint32_t id) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b) return;
    b->moveAxes = vec3(1, 1, 0);
    b->turnAxes = vec3(0, 0, 1);
}

void opx_body_apply_force(OPXPhysicsWorld* world, uint32_t id, Vec3 force) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b || b->isStatic) return;
    opx_body_wake(world, id);
    b->force = vec3_add(b->force, force);
}

void opx_body_apply_torque(OPXPhysicsWorld* world, uint32_t id, Vec3 torque) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b || b->isStatic) return;
    opx_body_wake(world, id);
    b->torque = vec3_add(b->torque, torque);
}

void opx_body_apply_impulse(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b || b->isStatic) return;
    opx_body_wake(world, id);
    b->velocity = vec3_add(b->velocity, opx_multiply(vec3_scale(impulse, b->invMass), b->moveAxes));
}

// ── Colliders ─────────────────────────────────────────────────────────────────

OPXCollider* opx_collider_get(OPXPhysicsWorld* world, uint32_t id) {
    return id < world->colliderCount && world->colliders[id].active ? &world->colliders[id] : NULL;
}

static uint32_t add_collider(OPXPhysicsWorld* world, uint32_t bodyID, OPXCollider shape) {
    OPXRigidBody* body = opx_body_get(world, bodyID);
    if (!body) {
        fprintf(stderr, "[Opxium Physics] Cannot add a collider: there is no body %u\n", bodyID);
        return OPX_INVALID_BODY;
    }
    uint32_t id = world->freeCollider;
    if (id != OPX_INVALID_BODY && !world->reporting) {
        world->freeCollider = world->colliders[id].next;
    } else {
        if (!opx_physics_reserve(&world->colliders, &world->colliderCapacity, world->colliderCount + 1,
                                 sizeof(*world->colliders))) return OPX_INVALID_BODY;
        id = world->colliderCount++;
    }
    shape.body   = bodyID;
    shape.next   = body->firstCollider;
    shape.active = true;
    world->colliders[id] = shape;
    body->firstCollider  = id;
    opx_body_wake(world, bodyID);
    trees_are_old(world);
    return id;
}

uint32_t opx_collider_add_aabb(OPXPhysicsWorld* world, uint32_t bodyID, Vec3 halfExtents) {
    return add_collider(world, bodyID, (OPXCollider){.type = OPX_COLLIDER_AABB, .aabb = {halfExtents}});
}

uint32_t opx_collider_add_box(OPXPhysicsWorld* world, uint32_t bodyID, Vec3 halfExtents) {
    return add_collider(world, bodyID, (OPXCollider){.type = OPX_COLLIDER_BOX, .aabb = {halfExtents}});
}

uint32_t opx_collider_add_sphere(OPXPhysicsWorld* world, uint32_t bodyID, float radius) {
    return add_collider(world, bodyID, (OPXCollider){.type = OPX_COLLIDER_SPHERE, .sphere = {radius}});
}

uint32_t opx_collider_add_capsule(OPXPhysicsWorld* world, uint32_t bodyID, float radius, float halfLength) {
    return add_collider(world, bodyID, (OPXCollider){.type = OPX_COLLIDER_CAPSULE, .capsule = {radius, halfLength}});
}

uint32_t opx_collider_add_hull(OPXPhysicsWorld* world, uint32_t bodyID, const Vec3* points, int count) {
    const char* why;
    OPXHull* hull = opx_hull_make(points, count, &why);
    if (!hull) {
        fprintf(stderr, "[Opxium Physics] Cannot make this shape of %d points: %s\n", count, why);
        return OPX_INVALID_BODY;
    }
    uint32_t id = add_collider(world, bodyID, (OPXCollider){.type = OPX_COLLIDER_HULL, .hull = hull});
    if (id == OPX_INVALID_BODY) free(hull);
    return id;
}

uint32_t opx_collider_add_polygon(OPXPhysicsWorld* world, uint32_t bodyID, const Vec2* points, int count, float halfDepth) {
    Vec3 corners[OPX_HULL_MAX_POINTS];
    if (count < 3 || count > OPX_HULL_MAX_POINTS / 2) {
        fprintf(stderr, "[Opxium Physics] A polygon needs 3 to %d points, not %d\n", OPX_HULL_MAX_POINTS / 2, count);
        return OPX_INVALID_BODY;
    }
    for (int i = 0; i < count; i++) {
        corners[2 * i]     = vec3(points[i].x, points[i].y, -halfDepth);
        corners[2 * i + 1] = vec3(points[i].x, points[i].y, halfDepth);
    }
    return opx_collider_add_hull(world, bodyID, corners, count * 2);
}

Vec3 opx_collider_centre(const OPXPhysicsWorld* world, uint32_t id) {
    if (id >= world->colliderCount || !world->colliders[id].active) return vec3_zero();
    const OPXCollider* c = &world->colliders[id];
    return c->type == OPX_COLLIDER_HULL ? vec3_add(c->offset, c->hull->centre) : c->offset;
}

void opx_collider_remove(OPXPhysicsWorld* world, uint32_t id) {
    if (id >= world->colliderCount || !world->colliders[id].active) return;
    opx_body_wake(world, world->colliders[id].body);
    uint32_t* link = &world->bodies[world->colliders[id].body].firstCollider;
    while (*link != id) link = &world->colliders[*link].next;
    *link = world->colliders[id].next;
    free_collider(world, id);
    trees_are_old(world);
}

// ── Mass and inertia ──────────────────────────────────────────────────────────
//
// Inertia is to turning what mass is to moving: how hard it is to start or stop. It depends on
// how far from the centre the mass is, so a long plank is easy to roll and hard to swing around.
//
// How the mass is spread is described by six numbers: the average over the whole shape of xx, yy,
// zz, xy, xz and yz. They can simply be added up for a body with several shapes.

static float ball_volume(float r) { return 4.18879f * r * r * r; }

static float volume(const OPXCollider* c) {
    const Vec3 h = c->aabb.halfExtents;
    if (c->type == OPX_COLLIDER_SPHERE) return ball_volume(c->sphere.radius);
    if (c->type == OPX_COLLIDER_CAPSULE)
        return ball_volume(c->capsule.radius) + 6.28319f * c->capsule.radius * c->capsule.radius * c->capsule.halfLength;
    if (c->type == OPX_COLLIDER_HULL) return c->hull->volume;
    return 8.0f * h.x * h.y * h.z;
}

static void mass_spread(const OPXCollider* c, float spread[6]) {
    Vec3 centre = vec3_zero(), o = c->offset;
    memset(spread, 0, 6 * sizeof(float));
    if (c->type == OPX_COLLIDER_HULL) {
        memcpy(spread, c->hull->spread, 6 * sizeof(float));
        centre = c->hull->centre;
    } else if (c->type == OPX_COLLIDER_SPHERE) {
        spread[0] = spread[1] = spread[2] = 0.2f * c->sphere.radius * c->sphere.radius;
    } else if (c->type == OPX_COLLIDER_CAPSULE) {   // a cylinder and two half balls at its ends
        float r = c->capsule.radius, h = c->capsule.halfLength, total = volume(c);
        float ends = total > 0.0f ? ball_volume(r) / total : 1.0f, middle = 1.0f - ends;
        spread[0] = spread[2] = middle * 0.25f * r * r + ends * 0.2f * r * r;
        spread[1] = middle * h * h / 3.0f + ends * (0.2f * r * r + h * h + 0.75f * h * r);
    } else {
        for (int k = 0; k < 3; k++) spread[k] = c->aabb.halfExtents.v[k] * c->aabb.halfExtents.v[k] / 3.0f;
    }
    static const int first[6] = {0, 1, 2, 0, 0, 1}, second[6] = {0, 1, 2, 1, 2, 2};
    for (int k = 0; k < 6; k++) {
        int a = first[k], b = second[k];
        spread[k] += o.v[a] * centre.v[b] + centre.v[a] * o.v[b] + o.v[a] * o.v[b];
    }
}

static void prepare_body(const OPXPhysicsWorld* world, const OPXRigidBody* b, Solver* s) {
    memset(s, 0, sizeof(*s));
    if (!opx_body_awake(b)) return;
    s->invMass = vec3_scale(b->moveAxes, b->invMass);

    float total = 0.0f, sum[6] = {0};
    for (uint32_t c = b->firstCollider; c != OPX_INVALID_BODY; c = world->colliders[c].next) {
        const OPXCollider* col = &world->colliders[c];
        if (col->isTrigger) continue;
        if (col->type == OPX_COLLIDER_AABB) return;   // never turns: zero inverse inertia
        float part = volume(col), spread[6];
        mass_spread(col, spread);
        for (int k = 0; k < 6; k++) sum[k] += part * spread[k];
        total += part;
    }
    if (!(total > 0.0f)) return;
    for (int k = 0; k < 6; k++) sum[k] *= b->mass / total;

    // Inertia around the body's own axes, as a matrix, and its inverse
    float xx = sum[1] + sum[2], yy = sum[0] + sum[2], zz = sum[0] + sum[1], xy = -sum[3], xz = -sum[4], yz = -sum[5];
    Vec3 inverse[3] = {{{0}}, {{0}}, {{0}}};
    if (xy == 0.0f && xz == 0.0f && yz == 0.0f) {
        if (xx > 0.0f) inverse[0].x = 1.0f / xx;
        if (yy > 0.0f) inverse[1].y = 1.0f / yy;
        if (zz > 0.0f) inverse[2].z = 1.0f / zz;
    } else {
        Vec3 c0 = vec3(xx, xy, xz), c1 = vec3(xy, yy, yz), c2 = vec3(xz, yz, zz);
        float det = vec3_dot(c0, vec3_cross(c1, c2));
        if (!(det > 0.0f)) return;
        inverse[0] = vec3_scale(vec3_cross(c1, c2), 1.0f / det);
        inverse[1] = vec3_scale(vec3_cross(c2, c0), 1.0f / det);
        inverse[2] = vec3_scale(vec3_cross(c0, c1), 1.0f / det);
    }
    // Turned along with the body: rotate into the body, divide there, rotate back
    for (int k = 0; k < 3; k++) {
        Vec3 axis = vec3_zero();
        axis.v[k] = b->turnAxes.v[k];
        Vec3 in = quat_rotate(opx_undo(b->rotation), axis);
        Vec3 spin = vec3_add(vec3_add(vec3_scale(inverse[0], in.x), vec3_scale(inverse[1], in.y)), vec3_scale(inverse[2], in.z));
        s->invInertia[k] = opx_multiply(quat_rotate(b->rotation, spin), b->turnAxes);
    }
}

void opx_body_apply_impulse_at(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse, Vec3 point) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b || b->isStatic) return;
    opx_body_apply_impulse(world, id, impulse);   // wakes it
    Solver s;
    prepare_body(world, b, &s);
    b->angularVel = vec3_add(b->angularVel, opx_turn_by(&s, vec3_cross(vec3_sub(point, b->position), impulse)));
}

// ── Step ──────────────────────────────────────────────────────────────────────

// Turns forces into speed
static void add_forces(OPXPhysicsWorld* world, float dt) {
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody* b = &world->bodies[i];
        Solver* s = &world->work->solvers[i];
        prepare_body(world, b, s);
        if (!opx_body_awake(b)) continue;

        if (b->useGravity) b->force = vec3_add(b->force, vec3_scale(world->gravity, b->mass));
        b->velocity   = vec3_add(b->velocity, vec3_scale(opx_multiply(b->force, s->invMass), dt));
        b->velocity   = opx_multiply(vec3_scale(b->velocity, 1.0f - b->linearDamping), b->moveAxes);
        b->angularVel = vec3_add(b->angularVel, vec3_scale(opx_turn_by(s, b->torque), dt));
        b->angularVel = opx_multiply(vec3_scale(b->angularVel, 1.0f - b->angularDamping), b->turnAxes);
        b->force = b->torque = vec3_zero();
    }
}

static void solve(OPXPhysicsWorld* world, bool jointedOnly) {
    for (int pass = 0; pass < world->iterations; pass++) {
        opx_joints_solve(world);
        opx_contacts_solve(world, jointedOnly);
    }
}

// Joints that have come apart a little are pulled back with some extra speed. That is only for the
// movement of this step, so it is solved separately and then thrown away. Kept, it would pile up on
// top of the real speed, and something that keeps being pushed off its joint would go faster and
// faster. The real speeds wait in `way` and `turn` meanwhile, and the pushes of the contacts in the
// list of the last step, which is not needed any more.
static void pull_joints_back(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    Contacts *now = &work->contacts, *spare = &work->lastContacts;
    if (!opx_physics_reserve(&spare->points, &spare->pointCapacity, now->pointCount, sizeof(ContactPoint))) return;
    if (!opx_joints_pull_back(world)) return;
    if (now->pointCount > 0) memcpy(spare->points, now->points, now->pointCount * sizeof(ContactPoint));
    solve(world, true);
    if (now->pointCount > 0) memcpy(now->points, spare->points, now->pointCount * sizeof(ContactPoint));
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody* b = &world->bodies[i];
        Solver* s = &work->solvers[i];
        Vec3 way = b->velocity, turn = b->angularVel;
        b->velocity   = s->way;
        b->angularVel = s->turn;
        s->way  = way;
        s->turn = turn;
    }
}

// Turns speed into movement
static void plan_movement(OPXPhysicsWorld* world, float dt) {
    Solver* solvers = world->work->solvers;
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        solvers[i].way  = world->bodies[i].velocity;
        solvers[i].turn = world->bodies[i].angularVel;
    }
    pull_joints_back(world);
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        solvers[i].way  = vec3_scale(solvers[i].way, dt);
        solvers[i].turn = vec3_scale(solvers[i].turn, dt);
    }
    opx_undo_overlaps(world);
    opx_stop_at_walls(world);
}

static void move_bodies(OPXPhysicsWorld* world) {
    const Solver* solvers = world->work->solvers;
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody* b = &world->bodies[i];
        if (!opx_body_awake(b)) continue;
        b->position = vec3_add(b->position, solvers[i].way);

        if (!(vec3_dot(solvers[i].turn, solvers[i].turn) > 0.0f)) continue;
        Vec3 half = vec3_scale(solvers[i].turn, 0.5f);
        Quat turn = quat_mul((Quat){{half.x, half.y, half.z, 0.0f}}, b->rotation), q = b->rotation;
        for (int k = 0; k < 4; k++) q.v[k] += turn.v[k];
        float length = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        for (int k = 0; k < 4; k++) b->rotation.v[k] = q.v[k] / length;
    }
}

static void report_contacts(OPXPhysicsWorld* world, const Contacts* list, uint32_t count) {
    for (uint32_t i = 0; i < count && world->onCollision; i++) {
        const Contact* c = &list->items[i];
        // An earlier call may have destroyed one of them
        if (!world->colliders[c->colliderA].active || !world->colliders[c->colliderB].active) continue;
        const ContactPoint* deepest = &list->points[c->firstPoint];
        for (uint32_t k = 1; k < c->pointCount; k++)
            if (list->points[c->firstPoint + k].depth > deepest->depth) deepest = &list->points[c->firstPoint + k];
        OPXContact contact = {
            .bodyA = c->a, .bodyB = c->b, .normal = c->normal, .depth = deepest->depth,
            .contactPoint = vec3_add(world->bodies[c->a].position, deepest->fromA),
            .colliderA = c->colliderA, .colliderB = c->colliderB, .speed = c->speed,
        };
        world->onCollision(&contact, world->collisionUserData);
    }
}

void opx_physics_step(OPXPhysicsWorld* world, float dt) {
    if (world->bodyCount == 0 || !(dt > 0.0f) || world->reporting) return;
    struct OPXPhysicsWork* work = opx_physics_work(world);
    if (!work || !opx_physics_reserve(&work->solvers, &work->solverCapacity, world->bodyCount, sizeof(Solver))) return;
    work->movingReady = false;   // positions may have been written directly
    if (!opx_refresh_trees(world)) return;

    opx_wake_disturbed(world);
    add_forces(world, dt);
    opx_find_contacts(world);
    opx_joints_start(world, dt);
    opx_contacts_start(world);
    solve(world, false);
    opx_joints_finish(world, dt);
    plan_movement(world, dt);
    move_bodies(world);

    uint32_t alreadyResting = work->resting.count;
    opx_fall_asleep(world, dt);
    work->movingReady = false;

    // Those asleep still touch, so they are reported as well
    world->reporting = true;
    report_contacts(world, &work->contacts, work->contacts.count);
    report_contacts(world, &work->resting, alreadyResting);
    world->reporting = false;
}

// ── The quick way ─────────────────────────────────────────────────────────────

static uint32_t flat_body(OPXPhysicsWorld* world, Vec2 position, float mass) {
    uint32_t id = opx_body_create(world, vec3(position.x, position.y, 0), mass);
    if (id != OPX_INVALID_BODY) opx_body_set_2d(world, id);
    return id;
}

uint32_t opx_physics_box2d(OPXPhysicsWorld* world, Vec2 position, Vec2 size, float mass) {
    uint32_t id = flat_body(world, position, mass);
    if (id != OPX_INVALID_BODY) opx_collider_add_box(world, id, vec3(size.x * 0.5f, size.y * 0.5f, 0.5f));
    return id;
}

uint32_t opx_physics_ball2d(OPXPhysicsWorld* world, Vec2 position, float radius, float mass) {
    uint32_t id = flat_body(world, position, mass);
    if (id != OPX_INVALID_BODY) opx_collider_add_sphere(world, id, radius);
    return id;
}

uint32_t opx_physics_capsule2d(OPXPhysicsWorld* world, Vec2 position, float radius, float height, float mass) {
    uint32_t id = flat_body(world, position, mass);
    if (id != OPX_INVALID_BODY) opx_collider_add_capsule(world, id, radius, fmaxf(height * 0.5f - radius, 0.0f));
    return id;
}

Vec2 opx_physics_position2d(OPXPhysicsWorld* world, uint32_t body) {
    const OPXRigidBody* b = opx_body_get(world, body);
    return b ? vec2(b->position.x, b->position.y) : vec2_zero();
}

float opx_physics_angle2d(OPXPhysicsWorld* world, uint32_t body) {
    const OPXRigidBody* b = opx_body_get(world, body);
    return b ? 2.0f * atan2f(b->rotation.z, b->rotation.w) : 0.0f;
}
