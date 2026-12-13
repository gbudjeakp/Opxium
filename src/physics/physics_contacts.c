#include "physics_internal.h"
#include <string.h>

#define OVERLAP_ALLOWED 0.01f   // resting bodies overlap this much, so that they keep touching
#define OVERLAP_FIXED   0.4f    // part of the remaining overlap that is undone each pass
#define BOUNCE_SPEED    1.0f    // slower hits do not bounce, or nothing would ever come to rest
#define SAME_POINT      0.02f   // a contact point this close (squared) to one of the last step is the same one

// ── Finding contacts ──────────────────────────────────────────────────────────

bool opx_contacts_reserve(Contacts* list, uint32_t contacts, uint32_t points) {
    return opx_physics_reserve(&list->items, &list->capacity, contacts, sizeof(Contact)) &&
           opx_physics_reserve(&list->points, &list->pointCapacity, points, sizeof(ContactPoint));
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
    if (!opx_contacts_reserve(&work->contacts, work->contacts.count + 1, work->contacts.pointCount + (uint32_t)m.count)) return;

    Contact* c = &work->contacts.items[work->contacts.count++];
    *c = (Contact){ca->body, cb->body, idA, idB, work->contacts.pointCount, (uint32_t)m.count, m.normal, {{{0}}, {{0}}},
                   sqrtf(fmaxf(a->friction, 0.0f) * fmaxf(b->friction, 0.0f)), 0.0f, ca->isTrigger || cb->isTrigger};
    // Any two directions at right angles to the normal and to each other
    Vec3 other = fabsf(m.normal.x) < 0.6f ? vec3(1, 0, 0) : vec3(0, 1, 0);
    c->slide[0] = vec3_norm(vec3_cross(m.normal, other));
    c->slide[1] = vec3_cross(m.normal, c->slide[0]);

    float bounciness = fminf(a->restitution, b->restitution);
    for (int i = 0; i < m.count; i++) {
        ContactPoint* p = &work->contacts.points[work->contacts.pointCount++];
        *p = (ContactPoint){.fromA = vec3_sub(m.point[i], a->position), .fromB = vec3_sub(m.point[i], b->position),
                            .depth = m.depth[i]};
        float closing = -vec3_dot(closing_velocity(a, b, p->fromA, p->fromB), m.normal);
        if (closing > BOUNCE_SPEED) p->bounce = closing * bounciness;
        if (closing > c->speed) c->speed = closing;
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
            ContactPoint* p = &work->contacts.points[c->firstPoint + k];
            for (uint32_t n = 0; n < last->pointCount; n++) {
                const ContactPoint* old = &work->lastContacts.points[last->firstPoint + n];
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

void opx_find_contacts(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    // This step's contacts become the last step's
    Contacts old = work->lastContacts;
    work->lastContacts = work->contacts;
    work->contacts = old;
    work->contacts.count = work->contacts.pointCount = 0;

    for (uint32_t i = 0; i < world->colliderCount; i++) {
        const OPXCollider* c = &world->colliders[i];
        if (!c->active || !opx_body_awake(&world->bodies[c->body]) || !opx_bounds_finite(&work->bounds[i])) continue;
        for (int t = 0; t < 2; t++) {
            OPXTreeWalk walk = opx_tree_walk(t == 0 ? &work->moving : &work->still, work->bounds[i]);
            for (uint32_t j; opx_tree_next(&walk, work->bounds, &j);) {
                const OPXCollider* d = &world->colliders[j];
                // Two that both move find each other twice; only one of those counts
                if (d->body == c->body || (j < i && opx_body_awake(&world->bodies[d->body]))) continue;
                if (opx_bodies_joined(world, c->body, d->body)) continue;
                add_contact(world, i < j ? i : j, i < j ? j : i);
            }
        }
    }
    remember_pushes(work);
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
        a->velocity   = vec3_sub(a->velocity, opx_multiply(push, solvers[c->a].invMass));
        a->angularVel = vec3_sub(a->angularVel, opx_turn_by(&solvers[c->a], vec3_cross(p->fromA, push)));
    }
    if (!b->isStatic) {
        b->velocity   = vec3_add(b->velocity, opx_multiply(push, solvers[c->b].invMass));
        b->angularVel = vec3_add(b->angularVel, opx_turn_by(&solvers[c->b], vec3_cross(p->fromB, push)));
    }
}

// How much push it takes at this point to change the speed along `direction` by 1
static float mass_along(const Solver* a, const Solver* b, const ContactPoint* p, Vec3 direction) {
    Vec3 armA = vec3_cross(p->fromA, direction), armB = vec3_cross(p->fromB, direction);
    float give = vec3_dot(opx_multiply(direction, direction), vec3_add(a->invMass, b->invMass)) +
                 vec3_dot(armA, opx_turn_by(a, armA)) + vec3_dot(armB, opx_turn_by(b, armB));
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

void opx_contacts_start(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    for (uint32_t i = 0; i < work->contacts.count; i++) {
        const Contact* c = &work->contacts.items[i];
        if (c->trigger) continue;
        for (uint32_t k = 0; k < c->pointCount; k++) {
            ContactPoint* p = &work->contacts.points[c->firstPoint + k];
            const Solver *a = &work->solvers[c->a], *b = &work->solvers[c->b];
            p->normal.mass = mass_along(a, b, p, c->normal);
            push_apart(world, c, p, c->normal, p->normal.push);
            for (int s = 0; s < 2; s++) {
                p->slide[s].mass = mass_along(a, b, p, c->slide[s]);
                push_apart(world, c, p, c->slide[s], p->slide[s].push);
            }
        }
    }
}

void opx_contacts_solve(OPXPhysicsWorld* world, bool jointedOnly) {
    struct OPXPhysicsWork* work = world->work;
    for (uint32_t i = 0; i < work->contacts.count; i++) {
        const Contact* c = &work->contacts.items[i];
        if (c->trigger) continue;
        if (jointedOnly && world->bodies[c->a].firstJoint == OPX_INVALID_BODY && world->bodies[c->b].firstJoint == OPX_INVALID_BODY) continue;
        for (uint32_t k = 0; k < c->pointCount; k++) {
            ContactPoint* p = &work->contacts.points[c->firstPoint + k];
            float grip = c->friction * p->normal.push;
            solve_push(world, c, p, &p->slide[0], c->slide[0], 0.0f, -grip, grip);
            solve_push(world, c, p, &p->slide[1], c->slide[1], 0.0f, -grip, grip);
            solve_push(world, c, p, &p->normal, c->normal, p->bounce, 0.0f, INFINITY);
        }
    }
}

// Moves bodies that overlap a little apart, without giving them any speed
void opx_undo_overlaps(OPXPhysicsWorld* world) {
    struct OPXPhysicsWork* work = world->work;
    for (int pass = 0; pass < 3; pass++) {
        for (uint32_t i = 0; i < work->contacts.count; i++) {
            const Contact* c = &work->contacts.items[i];
            if (c->trigger) continue;
            Solver *a = &work->solvers[c->a], *b = &work->solvers[c->b];
            float depth = 0.0f;
            for (uint32_t k = 0; k < c->pointCount; k++)
                depth = fmaxf(depth, work->contacts.points[c->firstPoint + k].depth);
            depth -= vec3_dot(vec3_sub(b->moved, a->moved), c->normal);   // what earlier passes did
            float give = vec3_dot(opx_multiply(c->normal, c->normal), vec3_add(a->invMass, b->invMass));
            if (depth <= OVERLAP_ALLOWED || give <= 1e-12f) continue;
            Vec3 move = vec3_scale(c->normal, (depth - OVERLAP_ALLOWED) * OVERLAP_FIXED / give);
            a->moved = vec3_sub(a->moved, opx_multiply(move, a->invMass));
            b->moved = vec3_add(b->moved, opx_multiply(move, b->invMass));
        }
    }
    for (uint32_t i = 0; i < world->bodyCount; i++)
        work->solvers[i].way = vec3_add(work->solvers[i].way, work->solvers[i].moved);
}
