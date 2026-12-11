#ifndef OPXIUM_ECS_H
#define OPXIUM_ECS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define OPX_MAX_ENTITIES    4096
#define OPX_MAX_COMPONENTS  64

typedef uint32_t OPXEntity;
#define OPX_INVALID_ENTITY  UINT32_MAX

typedef uint8_t  OPXComponentID;

// ── Component storage (dense packed array per type) ───────────────────────────

typedef struct {
    void*    data;          // packed component array (count * componentSize bytes)
    uint32_t sparse[OPX_MAX_ENTITIES]; // entity -> dense index
    OPXEntity dense[OPX_MAX_ENTITIES]; // dense index -> entity
    uint32_t count;
    size_t   componentSize;
    bool     registered;
} OPXComponentPool;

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
    uint64_t         componentMask[OPX_MAX_ENTITIES]; // which components each entity has
    bool             alive[OPX_MAX_ENTITIES];
    uint32_t         freeList[OPX_MAX_ENTITIES];
    uint32_t         freeCount;
    uint32_t         entityCount;
    OPXComponentID   nextComponentID;
    OPXSystem        systems[OPX_MAX_SYSTEMS];
    uint32_t         systemCount;
};

// ── World lifecycle ───────────────────────────────────────────────────────────

void        opx_world_init(OPXWorld* world);
void        opx_world_destroy(OPXWorld* world);

// ── Entity management ─────────────────────────────────────────────────────────

OPXEntity   opx_entity_create(OPXWorld* world);
void        opx_entity_destroy(OPXWorld* world, OPXEntity entity);
bool        opx_entity_alive(OPXWorld* world, OPXEntity entity);

// ── Component registration ────────────────────────────────────────────────────

// Call once at startup; returns a stable ID for the component type
OPXComponentID opx_component_register(OPXWorld* world, size_t componentSize);

// ── Component operations ──────────────────────────────────────────────────────

void* opx_component_add(OPXWorld* world, OPXEntity entity, OPXComponentID id);
void* opx_component_get(OPXWorld* world, OPXEntity entity, OPXComponentID id);
void  opx_component_remove(OPXWorld* world, OPXEntity entity, OPXComponentID id);
bool  opx_component_has(OPXWorld* world, OPXEntity entity, OPXComponentID id);

// ── System iteration ──────────────────────────────────────────────────────────

// Iterates all alive entities that have all components in the given mask.
// Callback receives the world, entity, and user data. Return false to stop.
typedef bool (*OPXSystemFn)(OPXWorld* world, OPXEntity entity, void* userData);

void opx_world_each(OPXWorld* world, uint64_t componentMask,
                    OPXSystemFn fn, void* userData);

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
// Systems may destroy entities or add/remove components; entities are re-checked as iteration
// reaches them. Pointers returned by opx_component_get stay valid only until a component of the
// same type is removed.
void opx_world_run_systems(OPXWorld* world, OPXSystemPhase phase, float dt);

#endif // OPXIUM_ECS_H
