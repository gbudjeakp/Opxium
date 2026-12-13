#include "physics_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OVERLAP_ALLOWED 0.01f   // resting bodies overlap this much, so that they keep touching
#define OVERLAP_FIXED   0.4f    // part of the remaining overlap that is undone each pass
#define BOUNCE_SPEED    1.0f    // slower hits do not bounce, or nothing would ever come to rest
#define SAME_POINT      0.02f   // a contact point this close (squared) to one of the last step is the same one

// One direction in which two bodies push each other at a contact point
typedef struct {
    float mass;      // how much push changes the speed along this direction by 1
    float push;      // total so far, also the first guess for the next step
} Push;

typedef struct {
    Vec3  fromA, fromB;   // from each body's centre to the point
    float depth;
    float bounce;         // speed at which they should part
    Push  normal, slide[2];
} ContactPoint;

// Two colliders that touch
typedef struct {
    uint32_t a, b, colliderA, colliderB;
    uint32_t firstPoint, pointCount;
    Vec3     normal, slide[2];      // A to B, and the two directions along the surface
    float    friction, speed;
    bool     trigger;
} Contact;

// What the solver needs to know about a body, worked out once per step
typedef struct {
    Vec3 invMass;         // per world axis: 0 where it is locked
    Vec3 invInertia[3];   // columns of a 3x3 matrix: torque in, spin out
    Vec3 moved;           // by undoing overlaps during this step
} Solver;

typedef struct { Contact* items; uint32_t count, capacity; } Contacts;
typedef struct { ContactPoint* items; uint32_t count, capacity; } Points;

struct OPXPhysicsWork {
    OPXTree   tree;
    bool      treeReady;       // false once something may have moved
    Contacts  contacts, lastContacts;
    Points    points, lastPoints;
    Solver*   solvers;         // per body
    uint32_t  solverCapacity;
    uint32_t* table;           // finds last step's contact for a pair of colliders; 0 = empty
    uint32_t  tableCapacity;
};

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
    world->freeBody     = OPX_INVALID_BODY;
    world->freeCollider = OPX_INVALID_BODY;
}

void opx_physics_destroy(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    if (work) {
        opx_tree_free(&work->tree);
        free(work->contacts.items);
        free(work->lastContacts.items);
        free(work->points.items);
        free(work->lastPoints.items);
        free(work->solvers);
        free(work->table);
        free(work);
    }
    free(world->bodies);
    free(world->colliders);
    memset(world, 0, sizeof(OPXPhysicsWorld));
    world->freeBody = world->freeCollider = OPX_INVALID_BODY;
}

// Anything that moves, adds or removes something calls this
static void tree_is_old(OPXPhysicsWorld* world) {
    if (world->work) world->work->treeReady = false;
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
    return id;
}

static void free_collider(OPXPhysicsWorld* world, uint32_t id) {
    world->colliders[id].active = false;
    world->colliders[id].next   = world->freeCollider;
    world->freeCollider = id;
}

void opx_body_destroy(OPXPhysicsWorld* world, uint32_t id) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b) return;
    for (uint32_t c = b->firstCollider; c != OPX_INVALID_BODY;) {
        uint32_t next = world->colliders[c].next;
        free_collider(world, c);
        c = next;
    }
    b->active = false;
    b->firstCollider = world->freeBody;   // a destroyed body uses this field for the list of free ids
    world->freeBody = id;
    tree_is_old(world);
}

void opx_body_move(OPXPhysicsWorld* world, uint32_t id, Vec3 position, Quat rotation) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b) return;
    b->position = position;
    b->rotation = rotation;
    tree_is_old(world);
}

void opx_body_set_2d(OPXPhysicsWorld* world, uint32_t id) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b) return;
    b->moveAxes = vec3(1, 1, 0);
    b->turnAxes = vec3(0, 0, 1);
}

void opx_body_apply_force(OPXPhysicsWorld* world, uint32_t id, Vec3 force) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (b && !b->isStatic) b->force = vec3_add(b->force, force);
}

void opx_body_apply_torque(OPXPhysicsWorld* world, uint32_t id, Vec3 torque) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (b && !b->isStatic) b->torque = vec3_add(b->torque, torque);
}

static Vec3 multiply(Vec3 a, Vec3 b) { return vec3(a.x * b.x, a.y * b.y, a.z * b.z); }

void opx_body_apply_impulse(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (b && !b->isStatic) b->velocity = vec3_add(b->velocity, multiply(vec3_scale(impulse, b->invMass), b->moveAxes));
}

// ── Colliders ─────────────────────────────────────────────────────────────────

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
    tree_is_old(world);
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

void opx_collider_remove(OPXPhysicsWorld* world, uint32_t id) {
    if (id >= world->colliderCount || !world->colliders[id].active) return;
    uint32_t* link = &world->bodies[world->colliders[id].body].firstCollider;
    while (*link != id) link = &world->colliders[*link].next;
    *link = world->colliders[id].next;
    free_collider(world, id);
    tree_is_old(world);
}

// ── Mass and inertia ──────────────────────────────────────────────────────────
//
// Inertia is to turning what mass is to moving: how hard it is to start or stop. It depends on
// how far from the centre the mass is, so a long plank is easy to roll and hard to swing around.

static float volume(const OPXCollider* c) {
    const Vec3 h = c->aabb.halfExtents;
    if (c->type == OPX_COLLIDER_SPHERE) return 4.18879f * c->sphere.radius * c->sphere.radius * c->sphere.radius;
    return 8.0f * h.x * h.y * h.z;
}

// For a mass of 1, around the body's centre
static Vec3 unit_inertia(const OPXCollider* c) {
    Vec3 o = multiply(c->offset, c->offset), i;
    if (c->type == OPX_COLLIDER_SPHERE) {
        float round = 0.4f * c->sphere.radius * c->sphere.radius;
        i = vec3(round, round, round);
    } else {
        Vec3 h = multiply(c->aabb.halfExtents, c->aabb.halfExtents);
        i = vec3((h.y + h.z) / 3.0f, (h.x + h.z) / 3.0f, (h.x + h.y) / 3.0f);
    }
    return vec3_add(i, vec3(o.y + o.z, o.x + o.z, o.x + o.y));
}

static Vec3 turn_by(const Solver* s, Vec3 torque) {
    return vec3_add(vec3_add(vec3_scale(s->invInertia[0], torque.x), vec3_scale(s->invInertia[1], torque.y)),
                    vec3_scale(s->invInertia[2], torque.z));
}

static void prepare_body(const OPXPhysicsWorld* world, const OPXRigidBody* b, Solver* s) {
    memset(s, 0, sizeof(*s));
    if (!b->active || b->isStatic) return;
    s->invMass = vec3_scale(b->moveAxes, b->invMass);

    float total = 0.0f;
    for (uint32_t c = b->firstCollider; c != OPX_INVALID_BODY; c = world->colliders[c].next) {
        const OPXCollider* col = &world->colliders[c];
        if (col->isTrigger) continue;
        if (col->type == OPX_COLLIDER_AABB) return;   // never turns: zero inverse inertia
        total += volume(col);
    }
    if (total <= 0.0f) return;
    Vec3 inertia = vec3_zero();   // around the body's own axes
    for (uint32_t c = b->firstCollider; c != OPX_INVALID_BODY; c = world->colliders[c].next) {
        const OPXCollider* col = &world->colliders[c];
        if (!col->isTrigger)
            inertia = vec3_add(inertia, vec3_scale(unit_inertia(col), b->mass * volume(col) / total));
    }
    // Turned along with the body: rotate into the body, divide there, rotate back
    Quat undo = {{-b->rotation.x, -b->rotation.y, -b->rotation.z, b->rotation.w}};
    for (int k = 0; k < 3; k++) {
        Vec3 axis = vec3_zero();
        axis.v[k] = b->turnAxes.v[k];
        Vec3 local = quat_rotate(undo, axis);
        for (int i = 0; i < 3; i++) local.v[i] = inertia.v[i] > 0.0f ? local.v[i] / inertia.v[i] : 0.0f;
        s->invInertia[k] = multiply(quat_rotate(b->rotation, local), b->turnAxes);
    }
}

void opx_body_apply_impulse_at(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse, Vec3 point) {
    OPXRigidBody* b = opx_body_get(world, id);
    if (!b || b->isStatic) return;
    Solver s;
    prepare_body(world, b, &s);
    opx_body_apply_impulse(world, id, impulse);
    b->angularVel = vec3_add(b->angularVel, turn_by(&s, vec3_cross(vec3_sub(point, b->position), impulse)));
}

// ── Finding contacts ──────────────────────────────────────────────────────────

static bool finite_bounds(const OPXBounds* b) {
    for (int k = 0; k < 3; k++)
        if (!isfinite(b->min.v[k]) || !isfinite(b->max.v[k])) return false;
    return true;
}

static bool refresh_tree(OPXPhysicsWorld* world) {
    if (!world->work && !(world->work = calloc(1, sizeof(*world->work)))) return false;
    OPXTree* tree = &world->work->tree;
    if (world->work->treeReady) return true;
    if (!opx_physics_reserve(&tree->items, &tree->itemCapacity, world->colliderCount, sizeof(*tree->items)) ||
        !opx_physics_reserve(&tree->bounds, &tree->boundsCapacity, world->colliderCount, sizeof(*tree->bounds)))
        return false;
    tree->itemCount = 0;
    for (uint32_t i = 0; i < world->colliderCount; i++) {
        const OPXCollider* c = &world->colliders[i];
        if (!c->active) continue;
        OPXWorldShape shape = opx_world_shape(&world->bodies[c->body], c);
        tree->bounds[i] = opx_world_shape_bounds(&shape);
        if (finite_bounds(&tree->bounds[i])) tree->items[tree->itemCount++] = i;   // a lost body hits nothing
    }
    return world->work->treeReady = opx_tree_build(tree);
}

// How fast the point on B moves as seen from the point on A
static Vec3 closing_velocity(const OPXRigidBody* a, const OPXRigidBody* b, Vec3 fromA, Vec3 fromB) {
    return vec3_sub(vec3_add(b->velocity, vec3_cross(b->angularVel, fromB)),
                    vec3_add(a->velocity, vec3_cross(a->angularVel, fromA)));
}

static void add_contact(OPXPhysicsWorld* world, uint32_t idA, uint32_t idB) {
    struct OPXPhysicsWork* work = world->work;
    const OPXCollider *ca = &world->colliders[idA], *cb = &world->colliders[idB];
    const OPXRigidBody *a = &world->bodies[ca->body], *b = &world->bodies[cb->body];
    OPXWorldShape shapeA = opx_world_shape(a, ca), shapeB = opx_world_shape(b, cb);
    OPXManifold m;
    if (!opx_world_shapes_touch(&shapeA, &shapeB, &m)) return;
    if (!opx_physics_reserve(&work->contacts.items, &work->contacts.capacity, work->contacts.count + 1, sizeof(Contact)) ||
        !opx_physics_reserve(&work->points.items, &work->points.capacity, work->points.count + (uint32_t)m.count,
                             sizeof(ContactPoint))) return;

    Contact* c = &work->contacts.items[work->contacts.count++];
    *c = (Contact){ca->body, cb->body, idA, idB, work->points.count, (uint32_t)m.count, m.normal, {{{0}}, {{0}}},
                   sqrtf(fmaxf(a->friction, 0.0f) * fmaxf(b->friction, 0.0f)), 0.0f, ca->isTrigger || cb->isTrigger};
    // Any two directions at right angles to the normal and to each other
    Vec3 other = fabsf(m.normal.x) < 0.6f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    c->slide[0] = vec3_norm(vec3_cross(m.normal, other));
    c->slide[1] = vec3_cross(m.normal, c->slide[0]);

    float bounciness = fminf(a->restitution, b->restitution);
    for (int i = 0; i < m.count; i++) {
        ContactPoint* p = &work->points.items[work->points.count++];
        *p = (ContactPoint){.fromA = vec3_sub(m.point[i], a->position), .fromB = vec3_sub(m.point[i], b->position),
                            .depth = m.depth[i]};
        float closing = -vec3_dot(closing_velocity(a, b, p->fromA, p->fromB), m.normal);
        if (closing > BOUNCE_SPEED) p->bounce = closing * bounciness;
        if (closing > c->speed) c->speed = closing;
    }
}

static void find_contacts(OPXPhysicsWorld* world) {
    const OPXTree* tree = &world->work->tree;
    for (uint32_t i = 0; i < world->colliderCount && tree->nodeCount > 0; i++) {
        const OPXCollider* c = &world->colliders[i];
        if (!c->active || world->bodies[c->body].isStatic || !finite_bounds(&tree->bounds[i])) continue;

        uint32_t stack[OPX_TREE_STACK], depth = 0;
        stack[depth++] = 0;
        while (depth > 0) {
            const OPXTreeNode* node = &tree->nodes[stack[--depth]];
            if (!opx_bounds_overlap(&node->bounds, &tree->bounds[i])) continue;
            if (node->count == 0) {
                stack[depth++] = node->first + 1;
                stack[depth++] = node->first;
                continue;
            }
            for (uint32_t k = 0; k < node->count; k++) {
                uint32_t j = tree->items[node->first + k];
                const OPXCollider* d = &world->colliders[j];
                if (d->body == c->body || !opx_bounds_overlap(&tree->bounds[i], &tree->bounds[j])) continue;
                // Two that both move find each other twice; only one of those counts
                if (!world->bodies[d->body].isStatic && j < i) continue;
                add_contact(world, i < j ? i : j, i < j ? j : i);
            }
        }
    }
}

// ── Remembering the last step ─────────────────────────────────────────────────
//
// A stack of crates pushes the same way every step. Starting from last step's answer rather than
// from nothing means a few iterations are enough.

static uint32_t pair_slot(uint32_t a, uint32_t b, uint32_t size) {
    uint32_t h = (a * 73856093u) ^ (b * 19349663u);
    return (h ^ (h >> 15)) & (size - 1);
}

static void remember_pushes(struct OPXPhysicsWork* work) {
    if (work->lastContacts.count == 0 || work->contacts.count == 0) return;
    uint32_t size = 64;   // a power of two, at most half full
    while (size < work->lastContacts.count * 2) size *= 2;
    if (!opx_physics_reserve(&work->table, &work->tableCapacity, size, sizeof(*work->table))) return;
    memset(work->table, 0, size * sizeof(*work->table));
    for (uint32_t i = 0; i < work->lastContacts.count; i++) {
        const Contact* c = &work->lastContacts.items[i];
        uint32_t slot = pair_slot(c->colliderA, c->colliderB, size);
        while (work->table[slot]) slot = (slot + 1) & (size - 1);
        work->table[slot] = i + 1;
    }
    for (uint32_t i = 0; i < work->contacts.count; i++) {
        const Contact* c = &work->contacts.items[i];
        const Contact* last = NULL;
        for (uint32_t slot = pair_slot(c->colliderA, c->colliderB, size); work->table[slot]; slot = (slot + 1) & (size - 1)) {
            const Contact* t = &work->lastContacts.items[work->table[slot] - 1];
            if (t->colliderA == c->colliderA && t->colliderB == c->colliderB) { last = t; break; }
        }
        if (!last || vec3_dot(last->normal, c->normal) < 0.95f) continue;
        for (uint32_t k = 0; k < c->pointCount; k++) {
            ContactPoint* p = &work->points.items[c->firstPoint + k];
            for (uint32_t n = 0; n < last->pointCount; n++) {
                const ContactPoint* old = &work->lastPoints.items[last->firstPoint + n];
                Vec3 apart = vec3_sub(p->fromA, old->fromA);
                if (vec3_dot(apart, apart) > SAME_POINT) continue;
                p->normal.push = old->normal.push;
                // The slide directions may have turned a little; carry over the push, not the numbers
                Vec3 slide = vec3_add(vec3_scale(last->slide[0], old->slide[0].push),
                                      vec3_scale(last->slide[1], old->slide[1].push));
                p->slide[0].push = vec3_dot(slide, c->slide[0]);
                p->slide[1].push = vec3_dot(slide, c->slide[1]);
                break;
            }
        }
    }
}

// ── Solving contacts ──────────────────────────────────────────────────────────
//
// Every contact point says: stop moving into each other, and slide only as far as friction
// allows. Fixing one can break its neighbour, so all of them are fixed in turn, a few times over
// (sequential impulses).

// Pushes the two bodies apart along `direction` at a contact point, changing speed and spin
static void push_apart(OPXPhysicsWorld* world, const Contact* c, const ContactPoint* p, Vec3 direction, float amount) {
    Solver* solvers = world->work->solvers;
    Vec3 push = vec3_scale(direction, amount);
    OPXRigidBody *a = &world->bodies[c->a], *b = &world->bodies[c->b];
    if (!a->isStatic) {
        a->velocity   = vec3_sub(a->velocity, multiply(push, solvers[c->a].invMass));
        a->angularVel = vec3_sub(a->angularVel, turn_by(&solvers[c->a], vec3_cross(p->fromA, push)));
    }
    if (!b->isStatic) {
        b->velocity   = vec3_add(b->velocity, multiply(push, solvers[c->b].invMass));
        b->angularVel = vec3_add(b->angularVel, turn_by(&solvers[c->b], vec3_cross(p->fromB, push)));
    }
}

// How much push it takes at this point to change the speed along `direction` by 1
static float mass_along(const Solver* a, const Solver* b, const ContactPoint* p, Vec3 direction) {
    Vec3 armA = vec3_cross(p->fromA, direction), armB = vec3_cross(p->fromB, direction);
    float give = vec3_dot(multiply(direction, direction), vec3_add(a->invMass, b->invMass)) +
                 vec3_dot(armA, turn_by(a, armA)) + vec3_dot(armB, turn_by(b, armB));
    return give > 1e-12f ? 1.0f / give : 0.0f;
}

// Adds to a push while keeping its total between `least` and `most`
static void solve_push(OPXPhysicsWorld* world, const Contact* c, ContactPoint* p, Push* push, Vec3 direction,
                       float wantedSpeed, float least, float most) {
    float speed = vec3_dot(closing_velocity(&world->bodies[c->a], &world->bodies[c->b], p->fromA, p->fromB), direction);
    float total = push->push + (wantedSpeed - speed) * push->mass;
    total = fmaxf(least, fminf(most, total));
    push_apart(world, c, p, direction, total - push->push);
    push->push = total;
}

static void solve_contacts(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    for (uint32_t i = 0; i < work->contacts.count; i++) {
        const Contact* c = &work->contacts.items[i];
        if (c->trigger) continue;
        for (uint32_t k = 0; k < c->pointCount; k++) {
            ContactPoint* p = &work->points.items[c->firstPoint + k];
            const Solver *a = &work->solvers[c->a], *b = &work->solvers[c->b];
            p->normal.mass = mass_along(a, b, p, c->normal);
            push_apart(world, c, p, c->normal, p->normal.push);
            for (int s = 0; s < 2; s++) {
                p->slide[s].mass = mass_along(a, b, p, c->slide[s]);
                push_apart(world, c, p, c->slide[s], p->slide[s].push);
            }
        }
    }
    for (int pass = 0; pass < world->iterations; pass++) {
        for (uint32_t i = 0; i < work->contacts.count; i++) {
            const Contact* c = &work->contacts.items[i];
            if (c->trigger) continue;
            for (uint32_t k = 0; k < c->pointCount; k++) {
                ContactPoint* p = &work->points.items[c->firstPoint + k];
                float grip = c->friction * p->normal.push;
                solve_push(world, c, p, &p->slide[0], c->slide[0], 0.0f, -grip, grip);
                solve_push(world, c, p, &p->slide[1], c->slide[1], 0.0f, -grip, grip);
                solve_push(world, c, p, &p->normal, c->normal, p->bounce, 0.0f, INFINITY);
            }
        }
    }
}

// Moves bodies that overlap a little apart, without giving them any speed
static void undo_overlaps(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    for (int pass = 0; pass < 3; pass++) {
        for (uint32_t i = 0; i < work->contacts.count; i++) {
            const Contact* c = &work->contacts.items[i];
            if (c->trigger) continue;
            Solver *a = &work->solvers[c->a], *b = &work->solvers[c->b];
            float depth = 0.0f;
            for (uint32_t k = 0; k < c->pointCount; k++)
                depth = fmaxf(depth, work->points.items[c->firstPoint + k].depth);
            depth -= vec3_dot(vec3_sub(b->moved, a->moved), c->normal);   // what earlier passes did
            float give = vec3_dot(multiply(c->normal, c->normal), vec3_add(a->invMass, b->invMass));
            if (depth <= OVERLAP_ALLOWED || give <= 1e-12f) continue;
            Vec3 move = vec3_scale(c->normal, (depth - OVERLAP_ALLOWED) * OVERLAP_FIXED / give);
            a->moved = vec3_sub(a->moved, multiply(move, a->invMass));
            b->moved = vec3_add(b->moved, multiply(move, b->invMass));
        }
    }
}

// ── Step ──────────────────────────────────────────────────────────────────────

// Turns forces into speed
static void add_forces(OPXPhysicsWorld* world, float dt) {
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody* b = &world->bodies[i];
        Solver* s = &world->work->solvers[i];
        prepare_body(world, b, s);
        if (!b->active || b->isStatic) continue;

        if (b->useGravity) b->force = vec3_add(b->force, vec3_scale(world->gravity, b->mass));
        b->velocity   = vec3_add(b->velocity, vec3_scale(multiply(b->force, s->invMass), dt));
        b->velocity   = multiply(vec3_scale(b->velocity, 1.0f - b->linearDamping), b->moveAxes);
        b->angularVel = vec3_add(b->angularVel, vec3_scale(turn_by(s, b->torque), dt));
        b->angularVel = multiply(vec3_scale(b->angularVel, 1.0f - b->angularDamping), b->turnAxes);
        b->force = b->torque = vec3_zero();
    }
}

// Turns speed into movement
static void move_bodies(OPXPhysicsWorld* world, float dt) {
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody* b = &world->bodies[i];
        if (!b->active || b->isStatic) continue;
        b->position = vec3_add(vec3_add(b->position, vec3_scale(b->velocity, dt)), world->work->solvers[i].moved);

        if (vec3_dot(b->angularVel, b->angularVel) <= 0.0f) continue;
        Vec3 half = vec3_scale(b->angularVel, 0.5f * dt);
        Quat turn = quat_mul((Quat){{half.x, half.y, half.z, 0.0f}}, b->rotation), q = b->rotation;
        for (int k = 0; k < 4; k++) q.v[k] += turn.v[k];
        float length = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        for (int k = 0; k < 4; k++) b->rotation.v[k] = q.v[k] / length;
    }
}

static void report_contacts(OPXPhysicsWorld* world) {
    if (!world->onCollision) return;
    world->reporting = true;
    for (uint32_t i = 0; i < world->work->contacts.count; i++) {
        const Contact* c = &world->work->contacts.items[i];
        // An earlier call may have destroyed one of them
        if (!world->colliders[c->colliderA].active || !world->colliders[c->colliderB].active) continue;
        const ContactPoint* deepest = &world->work->points.items[c->firstPoint];
        for (uint32_t k = 1; k < c->pointCount; k++)
            if (world->work->points.items[c->firstPoint + k].depth > deepest->depth)
                deepest = &world->work->points.items[c->firstPoint + k];
        OPXContact contact = {
            .bodyA = c->a, .bodyB = c->b, .normal = c->normal, .depth = deepest->depth,
            .contactPoint = vec3_add(world->bodies[c->a].position, deepest->fromA),
            .colliderA = c->colliderA, .colliderB = c->colliderB, .speed = c->speed,
        };
        world->onCollision(&contact, world->collisionUserData);
        if (!world->onCollision) break;
    }
    world->reporting = false;
}

void opx_physics_step(OPXPhysicsWorld* world, float dt) {
    if (world->bodyCount == 0 || !(dt > 0.0f) || world->reporting) return;
    tree_is_old(world);   // positions may have been written directly
    if (!refresh_tree(world)) return;
    struct OPXPhysicsWork* work = world->work;
    if (!opx_physics_reserve(&work->solvers, &work->solverCapacity, world->bodyCount, sizeof(Solver))) return;

    // This step's contacts become the last step's
    Contacts contacts = work->lastContacts;
    Points points = work->lastPoints;
    work->lastContacts = work->contacts;
    work->lastPoints = work->points;
    work->contacts = contacts;
    work->points = points;
    work->contacts.count = work->points.count = 0;

    add_forces(world, dt);
    find_contacts(world);
    remember_pushes(work);
    solve_contacts(world);
    undo_overlaps(world);
    move_bodies(world, dt);
    tree_is_old(world);
    report_contacts(world);
}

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

bool opx_physics_raycast(OPXPhysicsWorld* world, Vec3 from, Vec3 to, uint32_t ignoreBody, OPXPhysicsHit* hit) {
    if (world->colliderCount == 0 || !refresh_tree(world)) return false;
    const OPXTree* tree = &world->work->tree;
    if (tree->nodeCount == 0) return false;
    Vec3 way = vec3_sub(to, from), normal = vec3_zero();
    float nearest = 1.0f;
    uint32_t found = OPX_INVALID_BODY;

    uint32_t stack[OPX_TREE_STACK], depth = 0;
    stack[depth++] = 0;
    while (depth > 0) {
        const OPXTreeNode* node = &tree->nodes[stack[--depth]];
        if (!ray_meets(&node->bounds, from, way, nearest)) continue;
        if (node->count == 0) {
            stack[depth++] = node->first + 1;
            stack[depth++] = node->first;
            continue;
        }
        for (uint32_t k = 0; k < node->count; k++) {
            uint32_t id = tree->items[node->first + k];
            const OPXCollider* c = &world->colliders[id];
            if (c->isTrigger || c->body == ignoreBody) continue;
            OPXWorldShape shape = opx_world_shape(&world->bodies[c->body], c);
            float t;
            Vec3 n;
            if (opx_world_shape_ray(&shape, from, way, &t, &n) && (t < nearest || found == OPX_INVALID_BODY)) {
                nearest = t;
                normal  = n;
                found   = id;
            }
        }
    }
    if (found == OPX_INVALID_BODY) return false;
    if (hit) *hit = (OPXPhysicsHit){world->colliders[found].body, found, vec3_add(from, vec3_scale(way, nearest)),
                                    normal, vec3_len(way) * nearest};
    return true;
}
