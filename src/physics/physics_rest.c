#include "physics_internal.h"
#include <string.h>

// Most things in a game lie still most of the time. Working on them every step is a waste, so a
// group of bodies that has not moved for a moment falls asleep: it is not moved, not solved, and
// not even looked at, except to see whether something has come to touch it.
//
// The hard part is never to leave a body asleep that should move. What wakes one:
//   - the engine's own functions: a push, a joint, a new collider
//   - something that is awake and solid touches it
//   - a static body or a collider near it was moved, changed, added or removed
//   - its own fields, or the world's gravity, were written directly
// It always wakes together with everything that fell asleep with it.

#define SLEEP_AFTER 0.5f    // seconds
#define NEAR        0.05f   // how far around a change bodies are woken

// ── Waking up ─────────────────────────────────────────────────────────────────

void opx_body_wake(OPXPhysicsWorld* world, uint32_t id) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b) return;
    b->restTime = 0.0f;
    while (b->asleep) {   // round the ring, until we are back at the first
        b->asleep   = false;
        b->restTime = 0.0f;
        world->work->asleepCount--;
        world->work->woken = true;
        world->work->stillReady = world->work->movingReady = false;
        b = &world->bodies[b->nextAsleep];
    }
}

static void disturb(OPXPhysicsWorld* world, OPXBounds box) {
    struct OPXPhysicsWork* work = world->work;
    if (work->asleepCount == 0) return;   // nobody to wake
    if (!opx_physics_reserve(&work->disturbed, &work->disturbedCapacity, work->disturbedCount + 1, sizeof(OPXBounds))) return;
    Vec3 margin = vec3(NEAR, NEAR, NEAR);
    work->disturbed[work->disturbedCount++] = (OPXBounds){vec3_sub(box.min, margin), vec3_add(box.max, margin)};
}

// Wakes every sleeping body that something awake touches. Returns whether there were any.
static bool wake_touched(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    bool any = false;
    for (uint32_t i = 0; i < world->jointCount; i++) {
        const OPXJoint* j = &world->joints[i];
        if (!j->active) continue;
        const OPXRigidBody *a = &world->bodies[j->bodyA], *b = &world->bodies[j->bodyB];
        if ((a->asleep && opx_body_awake(b)) || (b->asleep && opx_body_awake(a))) {
            opx_body_wake(world, j->bodyA);
            opx_body_wake(world, j->bodyB);
            any = true;
        }
    }
    for (uint32_t i = 0; i < world->colliderCount; i++) {
        const OPXCollider* c = &world->colliders[i];
        if (!c->active || c->isTrigger || !opx_body_awake(&world->bodies[c->body]) || !opx_bounds_finite(&work->bounds[i])) continue;
        OPXTreeWalk walk = opx_tree_walk(&work->still, work->bounds[i]);
        for (uint32_t k; opx_tree_next(&walk, work->bounds, &k);) {
            const OPXCollider* d = &world->colliders[k];
            if (!world->bodies[d->body].asleep || d->isTrigger || opx_bodies_joined(world, c->body, d->body)) continue;
            OPXWorldShape a = opx_world_shape(&world->bodies[c->body], c), b = opx_world_shape(&world->bodies[d->body], d);
            OPXManifold m;
            if (!opx_world_shapes_touch(&a, &b, &m)) continue;
            opx_body_wake(world, d->body);
            any = true;
        }
    }
    return any;
}

// Contacts of bodies that woke up go back to the others, so that a stack carries on with the
// pushes it fell asleep with
static void recall_contacts(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    Contacts *rest = &work->resting, *live = &work->contacts;   // still those of the last step
    uint32_t count = 0, points = 0;
    for (uint32_t i = 0; i < rest->count; i++) {
        Contact c = rest->items[i];
        const OPXCollider *a = &world->colliders[c.colliderA], *b = &world->colliders[c.colliderB];
        if (!a->active || !b->active || a->body != c.a || b->body != c.b) continue;
        bool awake = opx_body_awake(&world->bodies[c.a]) || opx_body_awake(&world->bodies[c.b]);
        Contacts* to = awake ? live : rest;
        uint32_t *toCount = awake ? &live->count : &count, *toPoints = awake ? &live->pointCount : &points;
        if (awake && !opx_contacts_reserve(live, live->count + 1, live->pointCount + c.pointCount)) continue;
        memmove(&to->points[*toPoints], &rest->points[c.firstPoint], c.pointCount * sizeof(ContactPoint));
        c.firstPoint = *toPoints;
        to->items[(*toCount)++] = c;
        *toPoints += c.pointCount;
    }
    rest->count      = count;
    rest->pointCount = points;
}

void opx_wake_disturbed(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    bool gravityChanged = memcmp(&work->lastGravity, &world->gravity, sizeof(Vec3)) != 0;
    work->lastGravity = world->gravity;
    if (work->asleepCount > 0 && (gravityChanged || !(world->sleepSpeed > 0.0f)))
        for (uint32_t i = 0; i < world->bodyCount; i++)
            if (world->bodies[i].active && world->bodies[i].asleep) opx_body_wake(world, i);

    for (uint32_t i = 0; i < work->disturbedCount; i++) {
        OPXTreeWalk walk = opx_tree_walk(&work->still, work->disturbed[i]);
        for (uint32_t c; opx_tree_next(&walk, work->bounds, &c);)
            if (world->bodies[world->colliders[c].body].asleep) opx_body_wake(world, world->colliders[c].body);
    }
    work->disturbedCount = 0;
    // One that wakes up may touch a group that is still asleep
    while (work->asleepCount > 0 && wake_touched(world)) {}
    if (work->woken) recall_contacts(world);
    work->woken = false;
}

// ── Keeping the trees up to date ──────────────────────────────────────────────

static bool same(const void* a, const void* b, size_t size) { return memcmp(a, b, size) == 0; }

static void remember(OPXRigidBody* b) {
    b->lastPosition   = b->position;
    b->lastRotation   = b->rotation;
    b->lastVelocity   = b->velocity;
    b->lastAngularVel = b->angularVel;
}

static bool as_remembered(const OPXRigidBody* b) {
    return same(&b->position, &b->lastPosition, sizeof(Vec3)) && same(&b->rotation, &b->lastRotation, sizeof(Quat)) &&
           same(&b->velocity, &b->lastVelocity, sizeof(Vec3)) && same(&b->angularVel, &b->lastAngularVel, sizeof(Vec3));
}

// Games may write fields directly, so what lies still is compared with how it was
static void notice_changes(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody* b = &world->bodies[i];
        b->changed = false;
        if (!b->active) continue;
        if (b->asleep && (!as_remembered(b) || vec3_dot(b->force, b->force) > 0.0f || vec3_dot(b->torque, b->torque) > 0.0f))
            opx_body_wake(world, i);
        if (b->isStatic && (!b->inStillTree || !as_remembered(b))) {
            b->changed = true;
            work->stillReady = false;
            remember(b);
        }
        if (b->inStillTree != (b->isStatic || b->asleep)) work->stillReady = false;
    }
    for (uint32_t i = 0; i < work->seenCount; i++) {
        if (!work->seen[i].active) continue;
        const OPXCollider* c = &world->colliders[i];
        bool moved = !same(c, &work->seen[i], sizeof(*c)) || !world->bodies[c->body].inStillTree || world->bodies[c->body].changed;
        if (!moved) continue;
        work->stillReady = false;
        disturb(world, work->bounds[i]);   // where it was
    }
}

static OPXBounds bounds_of(const OPXPhysicsWorld* world, const OPXCollider* c) {
    OPXWorldShape shape = opx_world_shape(&world->bodies[c->body], c);
    return opx_world_shape_bounds(&shape);
}

static bool build_still(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    work->still.itemCount = 0;
    for (uint32_t i = 0; i < world->colliderCount; i++) {
        const OPXCollider* c = &world->colliders[i];
        const OPXRigidBody* b = &world->bodies[c->body];
        bool isNew = i >= work->seenCount || !same(c, &work->seen[i], sizeof(*c));
        memcpy(&work->seen[i], c, sizeof(*c));
        work->seen[i].active = c->active && (b->isStatic || b->asleep);
        if (!work->seen[i].active) continue;
        work->bounds[i] = bounds_of(world, c);
        if (!opx_bounds_finite(&work->bounds[i])) { work->seen[i].active = false; continue; }
        work->still.items[work->still.itemCount++] = i;
        if (b->isStatic && (isNew || b->changed)) disturb(world, work->bounds[i]);   // where it is now
    }
    work->seenCount = world->colliderCount;
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody* b = &world->bodies[i];
        b->inStillTree = b->active && (b->isStatic || b->asleep);
    }
    return opx_tree_build(&work->still, work->bounds);
}

static bool build_moving(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    work->moving.itemCount = 0;
    for (uint32_t i = 0; i < world->colliderCount; i++) {
        const OPXCollider* c = &world->colliders[i];
        if (!c->active || world->bodies[c->body].inStillTree) continue;
        work->bounds[i] = bounds_of(world, c);
        if (opx_bounds_finite(&work->bounds[i])) work->moving.items[work->moving.itemCount++] = i;   // a lost body hits nothing
    }
    return opx_tree_build(&work->moving, work->bounds);
}

bool opx_refresh_trees(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = opx_physics_work(world);
    if (!work) return false;
    if (work->stillReady && work->movingReady) return true;
    uint32_t count = world->colliderCount;
    if (!opx_physics_reserve(&work->bounds, &work->boundsCapacity, count, sizeof(OPXBounds)) ||
        !opx_physics_reserve(&work->seen, &work->seenCapacity, count, sizeof(OPXCollider)) ||
        !opx_physics_reserve(&work->still.items, &work->still.itemCapacity, count, sizeof(uint32_t)) ||
        !opx_physics_reserve(&work->moving.items, &work->moving.itemCapacity, count, sizeof(uint32_t))) return false;
    notice_changes(world);
    if (!work->stillReady && !build_still(world)) return false;
    if (!build_moving(world)) return false;
    return work->stillReady = work->movingReady = true;
}

// ── Falling asleep ────────────────────────────────────────────────────────────

// Every body leads to another one of its group, and the last of those stands for all. Following
// the way shortens it for the next time.
static uint32_t leader(uint32_t* island, uint32_t i) {
    while (island[i] != i) i = island[i] = island[island[i]];
    return i;
}

static void same_group(OPXPhysicsWorld* world, uint32_t a, uint32_t b) {
    if (world->bodies[a].isStatic || world->bodies[b].isStatic) return;   // the ground does not tie things together
    uint32_t* island = world->work->island;
    island[leader(island, a)] = leader(island, b);
}

static bool moves(const OPXRigidBody* b) {
    return b->isStatic && (b->changed || vec3_dot(b->velocity, b->velocity) > 0.0f || vec3_dot(b->angularVel, b->angularVel) > 0.0f);
}

// Is a motor still getting somewhere? One that pushes against its limit has arrived.
static bool runs(const OPXPhysicsWorld* world, uint32_t id) {
    const OPXJoint* j = &world->joints[id];
    if (!(j->motorStrength > 0.0f) || j->motorSpeed == 0.0f) return false;
    if (!j->limited) return true;
    float value = opx_joint_value(world, id);
    return j->motorSpeed > 0.0f ? value < j->most - 0.01f : value > j->least + 0.01f;
}

void opx_fall_asleep(OPXPhysicsWorld* world, float dt) {
    struct OPXPhysicsWork* work = world->work;
    if (!(world->sleepSpeed > 0.0f)) return;
    if (!opx_physics_reserve(&work->island, &work->islandCapacity, world->bodyCount, sizeof(uint32_t)) ||
        !opx_physics_reserve(&work->islandRest, &work->islandRestCapacity, world->bodyCount, sizeof(float))) return;

    bool anybody = false;
    float limit = world->sleepSpeed * world->sleepSpeed;
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody* b = &world->bodies[i];
        work->island[i]     = i;
        work->islandRest[i] = INFINITY;
        if (!opx_body_awake(b)) continue;
        // Being eased out of something else moves a body without giving it speed, so look at both
        Vec3 way = work->solvers[i].way;
        bool slow = vec3_dot(b->velocity, b->velocity) < limit && vec3_dot(b->angularVel, b->angularVel) < limit &&
                    vec3_dot(way, way) < limit * dt * dt;
        b->restTime = slow ? b->restTime + dt : 0.0f;
        anybody |= b->restTime >= SLEEP_AFTER;
    }
    if (!anybody) return;

    // Bodies that lean on each other or are joined sleep together or not at all
    for (uint32_t i = 0; i < work->contacts.count; i++) {
        const Contact* c = &work->contacts.items[i];
        if (c->trigger) continue;
        if (moves(&world->bodies[c->a])) world->bodies[c->b].restTime = 0.0f;   // carried by a lift
        if (moves(&world->bodies[c->b])) world->bodies[c->a].restTime = 0.0f;
        same_group(world, c->a, c->b);
    }
    for (uint32_t i = 0; i < world->jointCount; i++) {
        const OPXJoint* j = &world->joints[i];
        if (!j->active) continue;
        bool running = runs(world, i);
        if (running || moves(&world->bodies[j->bodyA])) world->bodies[j->bodyB].restTime = 0.0f;
        if (running || moves(&world->bodies[j->bodyB])) world->bodies[j->bodyA].restTime = 0.0f;
        same_group(world, j->bodyA, j->bodyB);
    }
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        if (!opx_body_awake(&world->bodies[i])) continue;
        float* rest = &work->islandRest[leader(work->island, i)];
        *rest = fminf(*rest, world->bodies[i].restTime);
        world->bodies[i].nextAsleep = i;
    }
    bool fell = false;
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody *b = &world->bodies[i], *first = &world->bodies[leader(work->island, i)];
        if (!opx_body_awake(b) || !(work->islandRest[leader(work->island, i)] >= SLEEP_AFTER)) continue;
        b->asleep   = true;
        b->velocity = b->angularVel = vec3_zero();
        remember(b);
        if (b != first) {
            b->nextAsleep     = first->nextAsleep;
            first->nextAsleep = i;
        }
        work->asleepCount++;
        fell = true;
    }
    if (!fell) return;
    work->stillReady = false;

    Contacts* rest = &work->resting;
    for (uint32_t i = 0; i < work->contacts.count; i++) {
        Contact c = work->contacts.items[i];
        if (opx_body_awake(&world->bodies[c.a]) || opx_body_awake(&world->bodies[c.b])) continue;
        if (!opx_contacts_reserve(rest, rest->count + 1, rest->pointCount + c.pointCount)) return;
        memcpy(&rest->points[rest->pointCount], &work->contacts.points[c.firstPoint], c.pointCount * sizeof(ContactPoint));
        c.firstPoint = rest->pointCount;
        c.speed      = 0.0f;
        rest->items[rest->count++] = c;
        rest->pointCount += c.pointCount;
    }
}
