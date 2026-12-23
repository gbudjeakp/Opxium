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
    bool  asleep;           // at rest, and skipped until something happens to it. Only read this.

    uint32_t firstCollider; // its colliders are a list: follow OPXCollider.next
    uint32_t firstJoint;

    // The engine's own notes
    float    restTime;      // seconds without moving
    uint32_t nextAsleep;    // those that fell asleep together are a ring, and wake up together
    bool     inStillTree, changed;
    Vec3     lastPosition, lastVelocity, lastAngularVel;
    Quat     lastRotation;
} OPXRigidBody;

// ── Collider shapes ───────────────────────────────────────────────────────────

typedef enum {
    OPX_COLLIDER_AABB,      // a box that never turns. Its body does not turn from hits either.
    OPX_COLLIDER_SPHERE,    // rolls
    OPX_COLLIDER_BOX,       // a box that turns with its body: crates, planks, dice
    OPX_COLLIDER_CAPSULE,   // a stick with round ends along the body's Y axis: people, logs, pills
    OPX_COLLIDER_HULL,      // any shape without dents: ramps, rocks, gems, 2D polygons
} OPXColliderType;

typedef struct {
    Vec3 halfExtents; // half-size in each axis
} OPXAABBShape;       // used by both kinds of box

typedef struct {
    float radius;
} OPXSphereShape;

typedef struct {
    float radius;
    float halfLength;   // half of the straight part. From tip to tip it is 2 * (halfLength + radius).
} OPXCapsuleShape;

// A shape made by stretching a skin around points. Sizes follow from the number of points: a solid
// with P corners has at most 2P - 4 sides and 3P - 6 edges.
#define OPX_HULL_MAX_POINTS 32
#define OPX_HULL_MAX_FACES  (2 * OPX_HULL_MAX_POINTS - 4)
#define OPX_HULL_MAX_EDGES  (3 * OPX_HULL_MAX_POINTS - 6)

typedef struct { uint8_t from, to, left, right; } OPXHullEdge;   // two corners and two sides

typedef struct {
    int     pointCount, faceCount, edgeCount;
    Vec3    points[OPX_HULL_MAX_POINTS];         // the corners, around the body's position
    Vec3    normals[OPX_HULL_MAX_FACES];         // where each side faces...
    float   limits[OPX_HULL_MAX_FACES];          // ...and how far out it is: inside is dot(normal, p) <= limit
    uint8_t firstCorner[OPX_HULL_MAX_FACES + 1]; // the corners of side f are corners[firstCorner[f]]
    uint8_t corners[2 * OPX_HULL_MAX_EDGES];     // up to corners[firstCorner[f + 1]], counterclockwise
    OPXHullEdge edges[OPX_HULL_MAX_EDGES];
    Vec3    centre;                              // of its mass
    float   volume, innerRadius;                 // the ball around the centre that just fits inside
    float   spread[6];                           // average of xx, yy, zz, xy, xz, yz over the inside
} OPXHull;

typedef struct {
    OPXColliderType type;
    union {
        OPXAABBShape    aabb;
        OPXSphereShape  sphere;
        OPXCapsuleShape capsule;
        const OPXHull*  hull;   // belongs to the collider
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

// ── Joints ────────────────────────────────────────────────────────────────────

typedef enum {
    OPX_JOINT_BALL,         // held together at a point, turning freely: a chain, a rag doll's shoulder
    OPX_JOINT_HINGE,        // turns around one axis: doors, wheels, levers
    OPX_JOINT_SLIDER,       // moves along one axis: lifts, pistons, drawers
    OPX_JOINT_WELD,         // no movement at all. With a breakForce it is glue.
    OPX_JOINT_DISTANCE,     // only the distance between two points counts: rods, ropes, springs
} OPXJointType;

// Hinges, sliders and distances have one thing that can still change, called the value here: an
// angle in radians (0 when the joint was made), how far B has moved (the same), or a distance.
typedef struct {
    OPXJointType type;
    uint32_t bodyA, bodyB;
    bool     active;
    bool     bodiesCollide;         // false: the two bodies pass through each other

    bool     limited;               // keeps the value between these two
    float    least, most;
    float    motorSpeed;            // how fast the motor changes the value, per second...
    float    motorStrength;         // ...and the force or torque it has for that. 0 = no motor.
    float    springFrequency;       // swings per second. 0 = no spring.
    float    springDamping;         // 0 = swings for ever, 1 = comes to rest without swinging
    float    springRest;            // the value the spring pulls towards
    float    breakForce;            // the joint is removed when it has to hold more. 0 = never.

    Vec3     held;                  // the force it held B with in the last step. Only read this.

    // The engine's own notes. Places and directions are as seen from each body.
    bool     gathered;
    Vec3     anchorA, anchorB, axisA, axisB, sideA;
    Quat     startTurn;             // B's rotation as seen from A when the joint was made
    float    pushes[8];             // last step's answer
    uint32_t nextOfA, nextOfB;      // the next joint of each body
} OPXJoint;

// ── Physics world ─────────────────────────────────────────────────────────────

typedef void (*OPXCollisionCallback)(OPXContact* contact, void* userData);

typedef struct {
    // The arrays grow when needed, so index them (world->bodies[id]) or call opx_body_get again
    // after creating bodies, rather than keeping a pointer. Check `active`: destroyed ones stay
    // in place until their id is used again.
    OPXRigidBody* bodies;
    OPXCollider*  colliders;
    OPXJoint*     joints;
    uint32_t      bodyCount;       // every id is below this
    uint32_t      colliderCount;
    uint32_t      jointCount;

    Vec3          gravity;
    int           iterations;      // more = stiffer stacks and chains, slower. 8 to begin with.
    float         sleepSpeed;      // slower than this for half a second is at rest. 0.05 to begin
                                   // with; 0 keeps everything awake.

    // Called once per pair of touching colliders each step, after everything has moved. It may
    // create and destroy bodies and colliders.
    OPXCollisionCallback onCollision;
    void*                collisionUserData;

    uint32_t      bodyCapacity, colliderCapacity, jointCapacity;
    uint32_t      freeBody, freeCollider, freeJoint;   // lists of ids to use again
    bool          reporting;                // inside the onCollision calls
    struct OPXPhysicsWork* work;            // search trees, contacts and solver memory
} OPXPhysicsWorld;

// ── API ───────────────────────────────────────────────────────────────────────

void     opx_physics_init(OPXPhysicsWorld* world);
void     opx_physics_step(OPXPhysicsWorld* world, float dt);
void     opx_physics_destroy(OPXPhysicsWorld* world);   // frees everything

// OPX_INVALID_BODY only if memory runs out. The id of a destroyed body is used again.
uint32_t opx_body_create(OPXPhysicsWorld* world, Vec3 position, float mass);
// Also removes its colliders and joints
void     opx_body_destroy(OPXPhysicsWorld* world, uint32_t id);
// NULL if there is no such body
OPXRigidBody* opx_body_get(OPXPhysicsWorld* world, uint32_t id);
// Puts a body somewhere else at once. Use this rather than writing the fields, so that raycasts
// made before the next step find it in its new place.
void     opx_body_move(OPXPhysicsWorld* world, uint32_t id, Vec3 position, Quat rotation);
// Keeps a body in the XY plane: it moves along X and Y and turns around Z. Give everything the
// same Z and the world is a 2D one.
void     opx_body_set_2d(OPXPhysicsWorld* world, uint32_t id);
// A body at rest falls asleep. Being hit, pushed or moved wakes it, and so does a change to what
// it lies on. Call this after changing something else it should react to, such as its friction.
void     opx_body_wake(OPXPhysicsWorld* world, uint32_t id);

void     opx_body_apply_force(OPXPhysicsWorld* world, uint32_t id, Vec3 force);      // over the next step
void     opx_body_apply_torque(OPXPhysicsWorld* world, uint32_t id, Vec3 torque);
void     opx_body_apply_impulse(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse);  // at once
// A push at a point in the world: off centre, it also makes the body spin
void     opx_body_apply_impulse_at(OPXPhysicsWorld* world, uint32_t id, Vec3 impulse, Vec3 point);

uint32_t opx_collider_add_aabb(OPXPhysicsWorld* world, uint32_t bodyID, Vec3 halfExtents);
uint32_t opx_collider_add_box(OPXPhysicsWorld* world, uint32_t bodyID, Vec3 halfExtents);
uint32_t opx_collider_add_sphere(OPXPhysicsWorld* world, uint32_t bodyID, float radius);
uint32_t opx_collider_add_capsule(OPXPhysicsWorld* world, uint32_t bodyID, float radius, float halfLength);
// The shape you get by wrapping these points: 4 to OPX_HULL_MAX_POINTS of them, not all in one
// plane, as seen from the body. They are copied. For a shape with dents, add several to one body.
uint32_t opx_collider_add_hull(OPXPhysicsWorld* world, uint32_t bodyID, const Vec3* points, int count);
// The same for a flat outline of at most OPX_HULL_MAX_POINTS / 2 points, `halfDepth` thick both ways
uint32_t opx_collider_add_polygon(OPXPhysicsWorld* world, uint32_t bodyID, const Vec2* points, int count, float halfDepth);
// For changing the offset, isTrigger or the size. NULL if there is no such collider. Do not keep
// the pointer: adding colliders can move them.
OPXCollider* opx_collider_get(OPXPhysicsWorld* world, uint32_t id);
// The middle of a collider's mass as seen from its body. A body balances on its position, so a
// shape that was not drawn around (0, 0) needs: colliders[id].offset = vec3_neg(<this>)
Vec3     opx_collider_centre(const OPXPhysicsWorld* world, uint32_t id);
void     opx_collider_remove(OPXPhysicsWorld* world, uint32_t id);

// ── The quick way ─────────────────────────────────────────────────────────────
// One call for a body with one shape, in a flat (2D) world. Give a mass of 0 for one that never
// moves: the ground, a wall. They return the body's id.
//
//   uint32_t ground = opx_physics_box2d(&engine->physics, vec2(0, -1), vec2(20, 1), 0);
//   uint32_t crate  = opx_physics_box2d(&engine->physics, vec2(0, 4), vec2(1, 1), 1);
//   uint32_t ball   = opx_physics_ball2d(&engine->physics, vec2(0.3f, 8), 0.5f, 1);

uint32_t opx_physics_box2d(OPXPhysicsWorld* world, Vec2 position, Vec2 size, float mass);
uint32_t opx_physics_ball2d(OPXPhysicsWorld* world, Vec2 position, float radius, float mass);
// A pill standing up: a person, a barrel on its end. `height` is from end to end.
uint32_t opx_physics_capsule2d(OPXPhysicsWorld* world, Vec2 position, float radius, float height, float mass);
// Where a body is and how far it has turned (radians, anticlockwise, as physics has Y up)
Vec2     opx_physics_position2d(OPXPhysicsWorld* world, uint32_t body);
float    opx_physics_angle2d(OPXPhysicsWorld* world, uint32_t body);

// Joints hold two bodies the way they are when you call this, so place them first. Points and
// axes are in the world. To hang something from the world, join it to a static body. In a 2D world
// a hinge has the axis (0, 0, 1). All return OPX_INVALID_BODY when a body does not exist.
uint32_t opx_joint_ball(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 point);
uint32_t opx_joint_hinge(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 point, Vec3 axis);
uint32_t opx_joint_slider(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 axis);
uint32_t opx_joint_weld(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB);
// A stick between the two points; a rope, which can also hang loose; and a spring
uint32_t opx_joint_rod(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 pointA, Vec3 pointB);
uint32_t opx_joint_rope(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 pointA, Vec3 pointB);
uint32_t opx_joint_spring(OPXPhysicsWorld* world, uint32_t bodyA, uint32_t bodyB, Vec3 pointA, Vec3 pointB,
                          float frequency, float damping);
void     opx_joint_remove(OPXPhysicsWorld* world, uint32_t id);
// NULL if there is no such joint, for example because it broke. Wake a body after changing fields.
OPXJoint* opx_joint_get(OPXPhysicsWorld* world, uint32_t id);

// What can still change about a hinge, slider or distance: see OPXJoint
float    opx_joint_value(const OPXPhysicsWorld* world, uint32_t id);
void     opx_joint_set_limits(OPXPhysicsWorld* world, uint32_t id, float least, float most);
void     opx_joint_set_motor(OPXPhysicsWorld* world, uint32_t id, float speed, float strength);
void     opx_joint_set_spring(OPXPhysicsWorld* world, uint32_t id, float frequency, float damping);
// Where the joint holds each body now, in the world: for drawing a rope
void     opx_joint_points(const OPXPhysicsWorld* world, uint32_t id, Vec3* pointA, Vec3* pointB);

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
