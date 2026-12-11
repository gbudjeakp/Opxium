#include "opxium/physics.h"
#include <string.h>
#include <stdio.h>
#include <math.h>

void opx_physics_init(OPXPhysicsWorld* world) {
    memset(world, 0, sizeof(OPXPhysicsWorld));
    world->gravity = vec3(0.0f, OPX_GRAVITY, 0.0f);
}

void opx_physics_destroy(OPXPhysicsWorld* world) {
    memset(world, 0, sizeof(OPXPhysicsWorld));
}

uint32_t opx_body_create(OPXPhysicsWorld* world, Vec3 position, float mass) {
    if (world->bodyCount >= OPX_MAX_BODIES) {
        fprintf(stderr, "[Opxium Physics] Body limit reached\n");
        return UINT32_MAX;
    }
    uint32_t id = world->bodyCount++;
    OPXRigidBody* b = &world->bodies[id];
    memset(b, 0, sizeof(OPXRigidBody));
    b->position       = position;
    b->rotation       = quat_identity();
    b->mass           = mass;
    b->invMass        = (mass > 0.0f) ? 1.0f / mass : 0.0f;
    b->isStatic       = (mass == 0.0f);
    b->useGravity     = !b->isStatic;
    b->restitution    = 0.3f;
    b->linearDamping  = 0.02f;
    b->angularDamping = 0.05f;
    b->active         = true;
    return id;
}

void opx_body_destroy(OPXPhysicsWorld* world, uint32_t id) {
    if (id < world->bodyCount)
        world->bodies[id].active = false;
}

void opx_body_apply_force(OPXPhysicsWorld* world, uint32_t id, Vec3 force) {
    if (id < world->bodyCount && !world->bodies[id].isStatic)
        world->bodies[id].force = vec3_add(world->bodies[id].force, force);
}

void opx_body_apply_impulse(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse) {
    if (id >= world->bodyCount) return;
    OPXRigidBody* b = &world->bodies[id];
    if (!b->isStatic)
        b->velocity = vec3_add(b->velocity, vec3_scale(impulse, b->invMass));
}

uint32_t opx_collider_add_aabb(OPXPhysicsWorld* world, uint32_t bodyID, Vec3 halfExtents) {
    if (world->colliderCount >= OPX_MAX_COLLIDERS) return UINT32_MAX;
    uint32_t id = world->colliderCount++;
    OPXCollider* c = &world->colliders[id];
    memset(c, 0, sizeof(OPXCollider));
    c->type         = OPX_COLLIDER_AABB;
    c->aabb.halfExtents = halfExtents;
    c->active       = true;
    // store bodyID in offset.x as a cheap association (real engine would be a proper link)
    c->offset.x     = (float)bodyID; // used as body index
    return id;
}

uint32_t opx_collider_add_sphere(OPXPhysicsWorld* world, uint32_t bodyID, float radius) {
    if (world->colliderCount >= OPX_MAX_COLLIDERS) return UINT32_MAX;
    uint32_t id = world->colliderCount++;
    OPXCollider* c = &world->colliders[id];
    memset(c, 0, sizeof(OPXCollider));
    c->type         = OPX_COLLIDER_SPHERE;
    c->sphere.radius = radius;
    c->active       = true;
    c->offset.x     = (float)bodyID;
    return id;
}

// ── Collision detection ───────────────────────────────────────────────────────

bool opx_aabb_vs_aabb(Vec3 posA, Vec3 halfA, Vec3 posB, Vec3 halfB, OPXContact* out) {
    Vec3 d = vec3_sub(posB, posA);
    float overlapX = (halfA.x + halfB.x) - fabsf(d.x);
    float overlapY = (halfA.y + halfB.y) - fabsf(d.y);
    float overlapZ = (halfA.z + halfB.z) - fabsf(d.z);

    if (overlapX <= 0 || overlapY <= 0 || overlapZ <= 0) return false;

    if (out) {
        // Push out along axis of least penetration
        if (overlapX < overlapY && overlapX < overlapZ) {
            out->depth  = overlapX;
            out->normal = vec3(d.x < 0 ? -1.0f : 1.0f, 0, 0);
        } else if (overlapY < overlapZ) {
            out->depth  = overlapY;
            out->normal = vec3(0, d.y < 0 ? -1.0f : 1.0f, 0);
        } else {
            out->depth  = overlapZ;
            out->normal = vec3(0, 0, d.z < 0 ? -1.0f : 1.0f);
        }
        out->contactPoint = vec3_add(posA, vec3_scale(out->normal, halfA.x));
    }
    return true;
}

bool opx_sphere_vs_sphere(Vec3 posA, float rA, Vec3 posB, float rB, OPXContact* out) {
    Vec3  d    = vec3_sub(posB, posA);
    float dist = vec3_len(d);
    float sum  = rA + rB;
    if (dist >= sum) return false;

    if (out) {
        out->depth        = sum - dist;
        out->normal       = dist > 1e-7f ? vec3_scale(d, 1.0f / dist) : vec3(0,1,0);
        out->contactPoint = vec3_add(posA, vec3_scale(out->normal, rA));
    }
    return true;
}

bool opx_aabb_vs_sphere(Vec3 aabbPos, Vec3 half, Vec3 sphPos, float r, OPXContact* out) {
    // Closest point on AABB to sphere center
    Vec3 closest = vec3(
        OPX_CLAMP(sphPos.x, aabbPos.x - half.x, aabbPos.x + half.x),
        OPX_CLAMP(sphPos.y, aabbPos.y - half.y, aabbPos.y + half.y),
        OPX_CLAMP(sphPos.z, aabbPos.z - half.z, aabbPos.z + half.z)
    );
    Vec3 d    = vec3_sub(sphPos, closest);
    float dist = vec3_len(d);
    if (dist >= r) return false;

    if (out) {
        out->depth        = r - dist;
        out->normal       = dist > 1e-7f ? vec3_scale(d, 1.0f / dist) : vec3(0,1,0);
        out->contactPoint = closest;
    }
    return true;
}

// ── Collision response (impulse-based) ───────────────────────────────────────

static void resolve_contact(OPXPhysicsWorld* world, OPXContact* contact) {
    OPXRigidBody* a = &world->bodies[contact->bodyA];
    OPXRigidBody* b = &world->bodies[contact->bodyB];

    // Positional correction (Baumgarte)
    float correction = OPX_MAX(contact->depth - 0.01f, 0.0f) * 0.4f
                       / (a->invMass + b->invMass);
    Vec3 corrVec = vec3_scale(contact->normal, correction);
    if (!a->isStatic) a->position = vec3_sub(a->position, vec3_scale(corrVec, a->invMass));
    if (!b->isStatic) b->position = vec3_add(b->position, vec3_scale(corrVec, b->invMass));

    // Relative velocity along normal
    Vec3  relVel   = vec3_sub(b->velocity, a->velocity);
    float velAlongNormal = vec3_dot(relVel, contact->normal);
    if (velAlongNormal > 0) return; // separating

    float e = OPX_MIN(a->restitution, b->restitution);
    float j = -(1.0f + e) * velAlongNormal / (a->invMass + b->invMass);
    Vec3 impulse = vec3_scale(contact->normal, j);

    if (!a->isStatic) a->velocity = vec3_sub(a->velocity, vec3_scale(impulse, a->invMass));
    if (!b->isStatic) b->velocity = vec3_add(b->velocity, vec3_scale(impulse, b->invMass));
}

// ── Integration + step ────────────────────────────────────────────────────────

void opx_physics_step(OPXPhysicsWorld* world, float dt) {
    // Integrate forces → velocities → positions
    for (uint32_t i = 0; i < world->bodyCount; i++) {
        OPXRigidBody* b = &world->bodies[i];
        if (!b->active || b->isStatic) continue;

        if (b->useGravity)
            b->force = vec3_add(b->force, vec3_scale(world->gravity, b->mass));

        Vec3 accel  = vec3_scale(b->force, b->invMass);
        b->velocity = vec3_add(b->velocity, vec3_scale(accel, dt));
        b->velocity = vec3_scale(b->velocity, 1.0f - b->linearDamping);
        b->position = vec3_add(b->position, vec3_scale(b->velocity, dt));

        b->force = vec3_zero();
    }

    // Broadphase: naive O(n²) — sufficient for small scenes
    for (uint32_t i = 0; i < world->colliderCount; i++) {
        if (!world->colliders[i].active) continue;
        uint32_t idA = (uint32_t)world->colliders[i].offset.x;

        for (uint32_t j = i + 1; j < world->colliderCount; j++) {
            if (!world->colliders[j].active) continue;
            uint32_t idB = (uint32_t)world->colliders[j].offset.x;

            OPXRigidBody* a = &world->bodies[idA];
            OPXRigidBody* b = &world->bodies[idB];
            if (!a->active || !b->active) continue;
            if (a->isStatic && b->isStatic) continue;

            OPXCollider* ca = &world->colliders[i];
            OPXCollider* cb = &world->colliders[j];

            OPXContact contact = {0};
            contact.bodyA = idA;
            contact.bodyB = idB;

            bool hit = false;
            if (ca->type == OPX_COLLIDER_AABB && cb->type == OPX_COLLIDER_AABB)
                hit = opx_aabb_vs_aabb(a->position, ca->aabb.halfExtents,
                                       b->position, cb->aabb.halfExtents, &contact);
            else if (ca->type == OPX_COLLIDER_SPHERE && cb->type == OPX_COLLIDER_SPHERE)
                hit = opx_sphere_vs_sphere(a->position, ca->sphere.radius,
                                           b->position, cb->sphere.radius, &contact);
            else if (ca->type == OPX_COLLIDER_AABB && cb->type == OPX_COLLIDER_SPHERE)
                hit = opx_aabb_vs_sphere(a->position, ca->aabb.halfExtents,
                                         b->position, cb->sphere.radius, &contact);
            else if (ca->type == OPX_COLLIDER_SPHERE && cb->type == OPX_COLLIDER_AABB)
                hit = opx_aabb_vs_sphere(b->position, cb->aabb.halfExtents,
                                         a->position, ca->sphere.radius, &contact);

            if (hit) {
                if (world->onCollision)
                    world->onCollision(&contact, world->collisionUserData);
                if (!ca->isTrigger && !cb->isTrigger)
                    resolve_contact(world, &contact);
            }
        }
    }
}
