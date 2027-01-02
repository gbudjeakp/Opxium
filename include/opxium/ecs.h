#ifndef OPXIUM_ECS_H
#define OPXIUM_ECS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define OPX_MAX_COMPONENTS  64      // component types in one world, one bit each in a mask

typedef uint32_t OPXEntity;
#define OPX_INVALID_ENTITY     UINT32_MAX

typedef uint8_t  OPXComponentID;
#define OPX_INVALID_COMPONENT  UINT8_MAX

// ── Storage ───────────────────────────────────────────────────────────────────
//
// Everything grows as it is needed, so there is no fixed number of entities and an unused
// component type costs nothing. Use the functions below rather than these fields.

// A list of entities that can be walked quickly and that can find any one of them at once
typedef struct {
    OPXEntity* items;        // in order, without gaps unless something was removed during a walk
    uint32_t*  indexOf;      // entity -> place in items
    uint32_t   count, capacity, indexCapacity;
    uint32_t   holes;        // removed during a walk; closed when the walk ends
} OPXEntitySet;

// One component type. Components live in pages that are never moved or resized, so a pointer to
// one stays good until that component itself is removed.
typedef struct {
    OPXEntitySet owners;
    uint8_t**    pages;      // OPX_COMPONENT_PAGE components each
    uint32_t     pageCount;
    uint32_t*    slotOf;     // entity -> slot: page slot / OPX_COMPONENT_PAGE
    uint32_t     slotOfCapacity;
    uint32_t     slotCount;  // slots handed out so far
    uint32_t*    freeSlots;  // given back by removed components, used first
    uint32_t     freeSlotCount, freeSlotCapacity;
    size_t       componentSize;
    bool         registered;
} OPXComponentPool;

#define OPX_COMPONENT_PAGE 256

// ── Systems ───────────────────────────────────────────────────────────────────

#define OPX_MAX_SYSTEMS 64

// When a system runs. The engine runs UPDATE once per frame (after the update callback) and
// FIXED_UPDATE zero or more times per frame at the fixed timestep (after the fixed-update
// callback, before physics).
typedef enum {
    OPX_PHASE_UPDATE,
    OPX_PHASE_FIXED_UPDATE,
    OPX_PHASE_COUNT
} OPXSystemPhase;

typedef struct OPXWorld OPXWorld;

// Called once for every alive entity that owns all components in the system's mask
typedef void (*OPXSystemUpdateFn)(OPXWorld* world, OPXEntity entity, float dt, void* userData);

typedef struct {
    OPXSystemUpdateFn fn;
    void*             userData;
    uint64_t          mask;
    OPXSystemPhase    phase;
    bool              enabled;
} OPXSystem;

// ── World ─────────────────────────────────────────────────────────────────────

struct OPXWorld {
    OPXComponentPool pools[OPX_MAX_COMPONENTS];
    OPXEntitySet     entities;        // every alive entity
    uint64_t*        componentMask;   // per entity: which components it has
    uint64_t*        birth;           // per entity: 0 = not alive, else the number it was created as
    uint64_t         births;          // entities created so far
    uint32_t*        freeList;        // destroyed ids, used again first
    uint32_t         freeCount;
    uint32_t         entityLimit;     // ids handed out so far; every id is below this
    uint32_t         entityCapacity;  // room in the arrays above
    uint32_t         entityCount;     // alive now
    uint32_t         walking;         // how many walks over entities are running (they can nest)
    OPXComponentID   nextComponentID;
    OPXSystem        systems[OPX_MAX_SYSTEMS];
    uint32_t         systemCount;
};

// ── World lifecycle ───────────────────────────────────────────────────────────

void        opx_world_init(OPXWorld* world);
void        opx_world_destroy(OPXWorld* world);

// ── Entity management ─────────────────────────────────────────────────────────

// OPX_INVALID_ENTITY only if memory runs out. The id of a destroyed entity is used again.
OPXEntity   opx_entity_create(OPXWorld* world);
void        opx_entity_destroy(OPXWorld* world, OPXEntity entity);
bool        opx_entity_alive(OPXWorld* world, OPXEntity entity);

// A number no other entity in this world ever gets (1 for the first, 2 for the next...), or 0 if
// it is not alive. Keep it next to an id to find out later whether that id is still the same entity.
uint64_t    opx_entity_birth(OPXWorld* world, OPXEntity entity);

// ── Component registration ────────────────────────────────────────────────────

// Call once per component type at startup, before adding any; returns its id. A size of 0 is fine
// for a tag with no data. OPX_INVALID_COMPONENT when all OPX_MAX_COMPONENTS are taken.
OPXComponentID opx_component_register(OPXWorld* world, size_t componentSize);

// ── Component operations ──────────────────────────────────────────────────────

// Every component starts as zeros. A pointer to one stays good until that component is removed or
// its entity destroyed, whatever happens to other entities.

// NULL if the entity already has one, is not alive, or the type was never registered
void* opx_component_add(OPXWorld* world, OPXEntity entity, OPXComponentID id);
// NULL if the entity has none
void* opx_component_get(OPXWorld* world, OPXEntity entity, OPXComponentID id);
// The one it has, or a new one. NULL only if the entity is not alive or the type not registered.
void* opx_component_ensure(OPXWorld* world, OPXEntity entity, OPXComponentID id);
void  opx_component_remove(OPXWorld* world, OPXEntity entity, OPXComponentID id);
bool  opx_component_has(OPXWorld* world, OPXEntity entity, OPXComponentID id);
// How many entities have this component
uint32_t opx_component_count(const OPXWorld* world, OPXComponentID id);

// ── System iteration ──────────────────────────────────────────────────────────

// Calls `fn` for every alive entity that has all components in the mask (0 = every entity).
// Return false to stop. Only the owners of the rarest component in the mask are looked at, so the
// cost depends on how many of those there are, not on how many entities the world has.
//
// The callback may create and destroy entities and add and remove components. Whatever no longer
// matches is skipped, and whatever is added is first seen by the next walk.
typedef bool (*OPXSystemFn)(OPXWorld* world, OPXEntity entity, void* userData);

void opx_world_each(OPXWorld* world, uint64_t componentMask,
                    OPXSystemFn fn, void* userData);

// The same on every core of the computer, for thousands of them. `fn` may read anything that no other
// call changes, and change only the components of its own entity; it may not make, destroy, add or remove
// anything, and not use the engine. Set a flag in a component and do those afterwards.
typedef void (*OPXParallelFn)(OPXWorld* world, OPXEntity entity, void* userData);
void opx_world_each_parallel(OPXWorld* world, uint64_t componentMask, OPXParallelFn fn, void* userData);

// Build a component mask from up to 8 component IDs (pass -1 to terminate)
uint64_t opx_mask(int id0, int id1, int id2, int id3,
                  int id4, int id5, int id6, int id7);

// ── Registered systems ────────────────────────────────────────────────────────

// Registers a system and returns its id, or -1 if the table is full or `fn` is NULL.
// Systems in the same phase run in registration order. A mask of 0 matches every alive entity.
int  opx_system_add(OPXWorld* world, OPXSystemPhase phase, uint64_t componentMask,
                    OPXSystemUpdateFn fn, void* userData);
void opx_system_set_enabled(OPXWorld* world, int systemId, bool enabled);

// Runs every enabled system of `phase` over the matching entities. The engine calls this for you.
// Each system visits entities the way opx_world_each does, with the same freedom to change things.
void opx_world_run_systems(OPXWorld* world, OPXSystemPhase phase, float dt);

#endif // OPXIUM_ECS_H
