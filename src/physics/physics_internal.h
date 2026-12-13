// Shared by the files of the physics world; not part of the engine's API
#ifndef OPXIUM_PHYSICS_INTERNAL_H
#define OPXIUM_PHYSICS_INTERNAL_H

#include "opxium/physics.h"
#include <stddef.h>

// Makes room for `needed` items, at least doubling. Returns false and changes nothing when
// memory runs out. `array` is the address of the array pointer.
bool opx_physics_reserve(void* array, uint32_t* capacity, uint32_t needed, size_t itemSize);

// ── Shapes in the world (physics_shapes.c) ────────────────────────────────────

typedef struct { Vec3 min, max; } OPXBounds;

typedef struct {
    bool  sphere;
    Vec3  centre;
    float radius;       // spheres
    Vec3  axis[3];      // boxes: the directions of the sides...
    float half[3];      // ...and half the length of each
} OPXWorldShape;

#define OPX_MANIFOLD_MAX 8

// Where two shapes touch: one direction, and up to OPX_MANIFOLD_MAX points
typedef struct {
    Vec3  normal;       // from A to B
    int   count;
    Vec3  point[OPX_MANIFOLD_MAX];
    float depth[OPX_MANIFOLD_MAX];
} OPXManifold;

OPXWorldShape opx_world_shape(const OPXRigidBody* body, const OPXCollider* collider);
OPXBounds     opx_world_shape_bounds(const OPXWorldShape* shape);
bool          opx_world_shapes_touch(const OPXWorldShape* a, const OPXWorldShape* b, OPXManifold* out);
// t is 0 at `from` and 1 at from + way
bool          opx_world_shape_ray(const OPXWorldShape* shape, Vec3 from, Vec3 way, float* t, Vec3* normal);

// ── Search tree (physics_tree.c) ──────────────────────────────────────────────
//
// Boxes in boxes: to find what is near something, only the parts of the tree that are near it
// have to be looked at. It is built again whenever something has moved; that is quick, and it
// keeps the tree good however things move.

typedef struct {
    OPXBounds bounds;
    uint32_t  first;    // leaf: first place in items. Otherwise: its first child; the other is next to it.
    uint32_t  count;    // leaf: how many items. Otherwise 0.
} OPXTreeNode;

typedef struct {
    OPXTreeNode* nodes;
    uint32_t*    items;      // collider ids
    OPXBounds*   bounds;     // per collider id
    uint32_t     nodeCount, itemCount;
    uint32_t     nodeCapacity, itemCapacity, boundsCapacity;
} OPXTree;

// `items` and `bounds` must be filled in. False when memory runs out.
bool opx_tree_build(OPXTree* tree);
void opx_tree_free(OPXTree* tree);

#define OPX_TREE_STACK 64   // deep enough for 2^32 items: every split is in half

static inline bool opx_bounds_overlap(const OPXBounds* a, const OPXBounds* b) {
    return a->min.x <= b->max.x && a->max.x >= b->min.x && a->min.y <= b->max.y && a->max.y >= b->min.y &&
           a->min.z <= b->max.z && a->max.z >= b->min.z;
}

#endif // OPXIUM_PHYSICS_INTERNAL_H
