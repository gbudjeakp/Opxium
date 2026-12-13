#ifndef OPXIUM_PHYSICS_H
#define OPXIUM_PHYSICS_H

#include "math.h"
#include <stdint.h>
#include <stdbool.h>

// Rigid bodies: things that fall, bounce, slide, tumble and stack. Y points up and sizes are
// meant to be roughly metres (a crate is 1, not 64).
//
// For a character walking on a tilemap use platformer.h (side view) or body25.h (seen from above)
// instead: those give you exact control, this gives you believable objects.

#define OPX_GRAVITY      -9.81f
#define OPX_INVALID_BODY UINT32_MAX   // also what a failed opx_collider_add_... returns

// ── Rigid body ────────────────────────────────────────────────────────────────

typedef struct {
    Vec3  position;         // also the centre of mass
    Vec3  velocity;
    Vec3  force;            // accumulated until the next step
    Quat  rotation;
    Vec3  angularVel;       // radians per second around each world axis
    Vec3  torque;           // accumulated until the next step

    float mass;             // 0 = static: never moves, whatever hits it
    float invMass;
    float restitution;      // bounciness [0..1]; the less bouncy of two bodies counts
    float friction;         // 0 = ice, 0.5 = wood (the default), 1 = rubber
    float linearDamping;    // part of the speed lost each step
    float angularDamping;

    // 1 = free, 0 = locked, for each world axis. See opx_body_set_2d.
    Vec3  moveAxes;
    Vec3  turnAxes;

    bool  isStatic;
    bool  useGravity;
    bool  active;           // false once destroyed

    uint32_t firstCollider; // its colliders are a list: follow OPXCollider.next
} OPXRigidBody;

// ── Collider shapes ───────────────────────────────────────────────────────────

typedef enum {
    OPX_COLLIDER_AABB,      // a box that never turns. Its body does not turn from hits either.
    OPX_COLLIDER_SPHERE,    // rolls
    OPX_COLLIDER_BOX,       // a box that turns with its body: crates, planks, dice
} OPXColliderType;

typedef struct {
    Vec3 halfExtents; // half-size in each axis
} OPXAABBShape;       // used by both kinds of box

typedef struct {
    float radius;
} OPXSphereShape;

typedef struct {
    OPXColliderType type;
    union {
        OPXAABBShape   aabb;
        OPXSphereShape sphere;
    };
    Vec3     offset;    // from the body's position; turns with the body, except for an AABB
    uint32_t body;      // who it belongs to
    uint32_t next;      // the next collider of the same body, or OPX_INVALID_BODY
    bool     isTrigger; // trigger = detect but don't resolve
    bool     active;
} OPXCollider;

// ── Contacts ──────────────────────────────────────────────────────────────────

typedef struct {
    uint32_t bodyA;
    uint32_t bodyB;
    Vec3     normal;       // from A to B
    float    depth;        // how far they overlap
    Vec3     contactPoint;
    uint32_t colliderA, colliderB;
    float    speed;        // how fast they were closing in when they met, e.g. for how loud a hit is
} OPXContact;

// ── Physics world ─────────────────────────────────────────────────────────────

typedef void (*OPXCollisionCallback)(OPXContact* contact, void* userData);

typedef struct {
    // Both arrays grow when needed, so index them (world->bodies[id]) or call opx_body_get again
    // after creating bodies, rather than keeping a pointer. Check `active`: destroyed ones stay
    // in place until their id is used again.
    OPXRigidBody* bodies;
    OPXCollider*  colliders;
    uint32_t      bodyCount;       // every id is below this
    uint32_t      colliderCount;

    Vec3          gravity;
    int           iterations;      // more = stiffer stacks, slower. 8 to begin with.

    // Called once per pair of touching colliders each step, after everything has moved. It may
    // create and destroy bodies and colliders.
    OPXCollisionCallback onCollision;
    void*                collisionUserData;

    uint32_t      bodyCapacity, colliderCapacity;
    uint32_t      freeBody, freeCollider;   // lists of ids to use again
    bool          reporting;                // inside the onCollision calls
    struct OPXPhysicsWork* work;            // search tree, contacts and solver memory
} OPXPhysicsWorld;

// ── API ───────────────────────────────────────────────────────────────────────

void     opx_physics_init(OPXPhysicsWorld* world);
void     opx_physics_step(OPXPhysicsWorld* world, float dt);
void     opx_physics_destroy(OPXPhysicsWorld* world);   // frees everything

// OPX_INVALID_BODY only if memory runs out. The id of a destroyed body is used again.
uint32_t opx_body_create(OPXPhysicsWorld* world, Vec3 position, float mass);
// Also removes its colliders
void     opx_body_destroy(OPXPhysicsWorld* world, uint32_t id);
// NULL if there is no such body
OPXRigidBody* opx_body_get(OPXPhysicsWorld* world, uint32_t id);
// Puts a body somewhere else at once. Use this rather than writing the fields, so that raycasts
// made before the next step find it in its new place.
void     opx_body_move(OPXPhysicsWorld* world, uint32_t id, Vec3 position, Quat rotation);
// Keeps a body in the XY plane: it moves along X and Y and turns around Z. Give everything the
// same Z and the world is a 2D one.
void     opx_body_set_2d(OPXPhysicsWorld* world, uint32_t id);

void     opx_body_apply_force(OPXPhysicsWorld* world, uint32_t id, Vec3 force);      // over the next step
void     opx_body_apply_torque(OPXPhysicsWorld* world, uint32_t id, Vec3 torque);
void     opx_body_apply_impulse(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse);  // at once
// A push at a point in the world: off centre, it also makes the body spin
void     opx_body_apply_impulse_at(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse, Vec3 point);

uint32_t opx_collider_add_aabb(OPXPhysicsWorld* world, uint32_t bodyID, Vec3 halfExtents);
uint32_t opx_collider_add_box(OPXPhysicsWorld* world, uint32_t bodyID, Vec3 halfExtents);
uint32_t opx_collider_add_sphere(OPXPhysicsWorld* world, uint32_t bodyID, float radius);
void     opx_collider_remove(OPXPhysicsWorld* world, uint32_t id);

// ── Raycast ───────────────────────────────────────────────────────────────────

typedef struct {
    uint32_t body, collider;
    Vec3     point;
    Vec3     normal;       // of the surface that was hit
    float    distance;     // from `from`, in world units
} OPXPhysicsHit;

// The first collider on the way from `from` to `to`. Triggers are ignored, and so is `ignoreBody`
// (whoever is shooting; OPX_INVALID_BODY for nobody). A ray that starts inside something hits it
// at distance 0. `hit` may be NULL.
bool opx_physics_raycast(OPXPhysicsWorld* world, Vec3 from, Vec3 to, uint32_t ignoreBody, OPXPhysicsHit* hit);

// ── Overlap tests ─────────────────────────────────────────────────────────────

// AABB vs AABB test (returns true and fills contact if overlapping)
bool opx_aabb_vs_aabb(Vec3 posA, Vec3 halfA, Vec3 posB, Vec3 halfB, OPXContact* out);
// Sphere vs sphere test
bool opx_sphere_vs_sphere(Vec3 posA, float rA, Vec3 posB, float rB, OPXContact* out);
// AABB vs sphere test; the normal points from the box to the sphere
bool opx_aabb_vs_sphere(Vec3 aabbPos, Vec3 half, Vec3 sphPos, float r, OPXContact* out);

#endif // OPXIUM_PHYSICS_H
