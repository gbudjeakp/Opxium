// Shared by the files of the physics world; not part of the engine's API
//
//   physics.c            bodies, colliders, mass and the step that ties everything together
//   physics_shapes.c     where two shapes touch, and where a ray meets a shape
//   physics_hull.c       turns points into a solid
//   physics_tree.c       finds what is near something
//   physics_contacts.c   keeps bodies out of each other
//   physics_joints.c     keeps bodies attached to each other
//   physics_rest.c       lets bodies sleep and wakes them up
//   physics_sweep.c      rays, and stopping fast bodies before they fly through something
#ifndef OPXIUM_PHYSICS_INTERNAL_H
#define OPXIUM_PHYSICS_INTERNAL_H

#include "opxium/physics.h"
#include <stddef.h>

// Makes room for `needed` items, at least doubling. Returns false and changes nothing when
// memory runs out. `array` is the address of the array pointer.
bool opx_physics_reserve(void* array, uint32_t* capacity, uint32_t needed, size_t itemSize);

static inline Vec3 opx_multiply(Vec3 a, Vec3 b) { return vec3(a.x * b.x, a.y * b.y, a.z * b.z); }
static inline Quat opx_undo(Quat q) { return (Quat){{-q.x, -q.y, -q.z, q.w}}; }

// ── Solids (physics_hull.c) ───────────────────────────────────────────────────

// NULL when the points do not make a solid, or memory runs out. `why` says which.
OPXHull* opx_hull_make(const Vec3* points, int count, const char** why);
extern const OPXHull opx_box_hull;   // corners at -1 and 1; only its corners, sides and edges are filled in

// ── Shapes in the world (physics_shapes.c) ────────────────────────────────────

typedef struct { Vec3 min, max; } OPXBounds;

typedef enum { OPX_SHAPE_SPHERE3, OPX_SHAPE_CAPSULE3, OPX_SHAPE_BOX3, OPX_SHAPE_HULL3 } OPXWorldShapeKind;

typedef struct {
    OPXWorldShapeKind kind;
    Vec3  centre;
    float radius;         // spheres and capsules
    Vec3  axis[3];        // the directions of a box's sides, or the body's own axes...
    float half[3];        // ...and half the length of each. A capsule is a line along axis[1].
    const OPXHull* hull;
} OPXWorldShape;

#define OPX_MANIFOLD_MAX 8

// Where two shapes touch: one direction, and up to OPX_MANIFOLD_MAX points
typedef struct {
    Vec3  normal;       // from A to B
    int   count;
    Vec3  point[OPX_MANIFOLD_MAX];
    float depth[OPX_MANIFOLD_MAX];
} OPXManifold;

// A ball, or two with everything in between, that is certain to be inside a shape
typedef struct { Vec3 end[2]; float radius; } OPXCore;

OPXWorldShape opx_world_shape(const OPXRigidBody* body, const OPXCollider* collider);
OPXBounds     opx_world_shape_bounds(const OPXWorldShape* shape);
OPXCore       opx_world_shape_core(const OPXWorldShape* shape);
bool          opx_world_shapes_touch(const OPXWorldShape* a, const OPXWorldShape* b, OPXManifold* out);
// Where a ball (radius 0: a point) that starts at `from` first touches the shape. t is 0 at `from`,
// which is also the answer when it starts inside, and 1 at from + way.
bool          opx_world_shape_ray(const OPXWorldShape* shape, Vec3 from, Vec3 way, float radius, float* t, Vec3* normal);

// ── Search tree (physics_tree.c) ──────────────────────────────────────────────
//
// Boxes in boxes: to find what is near something, only the parts of the tree that are near it
// have to be looked at. There are two: one for what moves, built again every step, and one for
// what lies still, built again only when something starts or stops moving.

typedef struct {
    OPXBounds bounds;
    uint32_t  first;    // leaf: first place in items. Otherwise: its first child; the other is next to it.
    uint32_t  count;    // leaf: how many items. Otherwise 0.
} OPXTreeNode;

typedef struct {
    OPXTreeNode* nodes;
    uint32_t*    items;      // collider ids
    uint32_t     nodeCount, itemCount;
    uint32_t     nodeCapacity, itemCapacity;
} OPXTree;

// `items` must be filled in; `bounds` is per collider id. False when memory runs out.
bool opx_tree_build(OPXTree* tree, const OPXBounds* bounds);
void opx_tree_free(OPXTree* tree);

// Goes through everything in a tree that may overlap a box:
//     OPXTreeWalk walk = opx_tree_walk(tree, box);
//     for (uint32_t id; opx_tree_next(&walk, bounds, &id);) ...
#define OPX_TREE_STACK 64   // deep enough for 2^32 items: every split is in half
typedef struct {
    const OPXTree* tree;
    OPXBounds box;
    uint32_t  stack[OPX_TREE_STACK], depth;
    uint32_t  item, itemEnd;
} OPXTreeWalk;

OPXTreeWalk opx_tree_walk(const OPXTree* tree, OPXBounds box);
bool        opx_tree_next(OPXTreeWalk* walk, const OPXBounds* bounds, uint32_t* id);

static inline bool opx_bounds_overlap(const OPXBounds* a, const OPXBounds* b) {
    return a->min.x <= b->max.x && a->max.x >= b->min.x && a->min.y <= b->max.y && a->max.y >= b->min.y &&
           a->min.z <= b->max.z && a->max.z >= b->min.z;
}

// False for a body with broken numbers, which then touches nothing
static inline bool opx_bounds_finite(const OPXBounds* b) {
    for (int k = 0; k < 3; k++)
        if (!isfinite(b->min.v[k]) || !isfinite(b->max.v[k])) return false;
    return true;
}

// ── What the step works with ──────────────────────────────────────────────────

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

typedef struct {
    Contact*      items;
    ContactPoint* points;
    uint32_t      count, pointCount, capacity, pointCapacity;
} Contacts;

// What the solver needs to know about a body, worked out once per step
typedef struct {
    Vec3  invMass;         // per world axis: 0 where it is locked
    Vec3  invInertia[3];   // columns of a 3x3 matrix: torque in, spin out
    Vec3  moved;           // by undoing overlaps during this step
    Vec3  way, turn;       // where this step takes it, and how far round
} Solver;

static inline Vec3 opx_turn_by(const Solver* s, Vec3 torque) {
    return vec3_add(vec3_add(vec3_scale(s->invInertia[0], torque.x), vec3_scale(s->invInertia[1], torque.y)),
                    vec3_scale(s->invInertia[2], torque.z));
}

// One thing a joint asks for: a speed of B, as seen from A, along a direction and around an axis
typedef struct {
    uint32_t a, b, joint;
    int      slot;                  // its place in OPXJoint.pushes
    Vec3     direction, turnA, turnB;
    float    mass, wanted, soft;    // soft: how much it gives way per unit of push
    float    back;                  // the part of `wanted` that puts an error right
    float    least, most, push;
} JointRow;

// Joints that hang together, with all their rows. First those that hold something fixed, which are
// solved together; a group with more of them than this is cut into pieces.
#define OPX_JOINT_FIXED_MAX 48
typedef struct {
    uint32_t firstRow, firstFactor;   // the factor is a triangle of numbers: see factorize
    int      fixed, free;
} JointBlock;

struct OPXPhysicsWork {
    OPXBounds*   bounds;            // per collider
    OPXTree      still, moving;
    bool         stillReady, movingReady;
    OPXCollider* seen;              // the colliders in the still tree as they were when it was built
    OPXBounds*   disturbed;         // places where something that lay still has changed
    uint32_t     boundsCapacity, seenCapacity, seenCount, disturbedCapacity, disturbedCount;

    Contacts     contacts, lastContacts;
    Contacts     resting;           // of sleeping bodies, kept for when they wake up
    uint32_t*    table;             // finds last step's contact for a pair of colliders; 0 = empty
    uint32_t     tableCapacity;

    Solver*      solvers;           // per body
    JointRow*    rows;
    JointBlock*  blocks;
    double*      factors;
    uint32_t*    group;             // joints of the group being gathered
    uint32_t     solverCapacity, rowCapacity, rowCount, blockCapacity, blockCount;
    uint32_t     factorCapacity, factorCount, groupCapacity;

    uint32_t*    island;            // per body: leads to the body that stands for its group
    float*       islandRest;        // per such body: how long the most restless one has been at rest
    uint32_t     islandCapacity, islandRestCapacity;
    uint32_t     asleepCount;
    bool         woken;             // `resting` may hold contacts of bodies that are awake
    Vec3         lastGravity;
};

static inline bool opx_body_awake(const OPXRigidBody* b) { return b->active && !b->isStatic && !b->asleep; }

// physics.c: the memory for all this, made when first needed. NULL when memory runs out.
struct OPXPhysicsWork* opx_physics_work(OPXPhysicsWorld* world);

// physics_contacts.c
bool opx_contacts_reserve(Contacts* list, uint32_t contacts, uint32_t points);
void opx_find_contacts(OPXPhysicsWorld* world);       // and starts from last step's pushes
void opx_contacts_start(OPXPhysicsWorld* world);      // applies those
void opx_contacts_solve(OPXPhysicsWorld* world, bool jointedOnly);   // one pass; jointedOnly: only those of bodies with a joint
void opx_undo_overlaps(OPXPhysicsWorld* world);

// physics_joints.c
bool opx_bodies_joined(const OPXPhysicsWorld* world, uint32_t a, uint32_t b);   // by a joint that stops them colliding
void opx_joints_start(OPXPhysicsWorld* world, float dt);
void opx_joints_solve(OPXPhysicsWorld* world);
bool opx_joints_pull_back(OPXPhysicsWorld* world);
void opx_joints_finish(OPXPhysicsWorld* world, float dt);   // remembers the pushes and breaks what must break

// physics_rest.c
bool opx_refresh_trees(OPXPhysicsWorld* world);
void opx_wake_disturbed(OPXPhysicsWorld* world);
void opx_fall_asleep(OPXPhysicsWorld* world, float dt);

// physics_sweep.c
void opx_stop_at_walls(OPXPhysicsWorld* world);       // shortens Solver.way

#endif // OPXIUM_PHYSICS_INTERNAL_H
