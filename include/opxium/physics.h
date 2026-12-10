#ifndef OPXIUM_PHYSICS_H
#define OPXIUM_PHYSICS_H

#include "math.h"
#include <stdint.h>
#include <stdbool.h>

#define OPX_MAX_BODIES      1024
#define OPX_MAX_COLLIDERS   1024
#define OPX_GRAVITY         -9.81f

// ── Rigid body ────────────────────────────────────────────────────────────────

typedef struct {
    Vec3  position;
    Vec3  velocity;
    Vec3  force;        // accumulated this frame
    Quat  rotation;
    Vec3  angularVel;
    Vec3  torque;

    float mass;         // 0 = static/infinite mass
    float invMass;
    float restitution;  // bounciness [0..1]
    float linearDamping;
    float angularDamping;

    bool  isStatic;
    bool  useGravity;
    bool  active;
} OPXRigidBody;

// ── Collider shapes ───────────────────────────────────────────────────────────

typedef enum {
    OPX_COLLIDER_AABB,
    OPX_COLLIDER_SPHERE,
} OPXColliderType;

typedef struct {
    Vec3 halfExtents; // half-size in each axis
} OPXAABBShape;

typedef struct {
    float radius;
} OPXSphereShape;

typedef struct {
    OPXColliderType type;
    union {
        OPXAABBShape   aabb;
        OPXSphereShape sphere;
    };
    Vec3 offset;    // local offset from body position
    bool isTrigger; // trigger = detect but don't resolve
    bool active;
} OPXCollider;

// ── Collision manifold ────────────────────────────────────────────────────────

typedef struct {
    uint32_t bodyA;
    uint32_t bodyB;
    Vec3     normal;    // from A to B
    float    depth;     // penetration depth
    Vec3     contactPoint;
} OPXContact;

// ── Physics world ─────────────────────────────────────────────────────────────

typedef void (*OPXCollisionCallback)(OPXContact* contact, void* userData);

typedef struct {
    OPXRigidBody  bodies[OPX_MAX_BODIES];
    OPXCollider   colliders[OPX_MAX_COLLIDERS];
    uint32_t      bodyCount;
    uint32_t      colliderCount;

    Vec3          gravity;

    OPXCollisionCallback onCollision;
    void*                collisionUserData;
} OPXPhysicsWorld;

// ── API ───────────────────────────────────────────────────────────────────────

void     opx_physics_init(OPXPhysicsWorld* world);
void     opx_physics_step(OPXPhysicsWorld* world, float dt);
void     opx_physics_destroy(OPXPhysicsWorld* world);

uint32_t opx_body_create(OPXPhysicsWorld* world, Vec3 position, float mass);
void     opx_body_destroy(OPXPhysicsWorld* world, uint32_t id);
void     opx_body_apply_force(OPXPhysicsWorld* world, uint32_t id, Vec3 force);
void     opx_body_apply_impulse(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse);

uint32_t opx_collider_add_aabb(OPXPhysicsWorld* world, uint32_t bodyID, Vec3 halfExtents);
uint32_t opx_collider_add_sphere(OPXPhysicsWorld* world, uint32_t bodyID, float radius);

// AABB vs AABB test (returns true and fills contact if overlapping)
bool opx_aabb_vs_aabb(Vec3 posA, Vec3 halfA, Vec3 posB, Vec3 halfB, OPXContact* out);
// Sphere vs sphere test
bool opx_sphere_vs_sphere(Vec3 posA, float rA, Vec3 posB, float rB, OPXContact* out);
// AABB vs sphere test
bool opx_aabb_vs_sphere(Vec3 aabbPos, Vec3 half, Vec3 sphPos, float r, OPXContact* out);

#endif // OPXIUM_PHYSICS_H
