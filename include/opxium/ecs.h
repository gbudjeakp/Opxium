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

// ── World ─────────────────────────────────────────────────────────────────────

typedef struct {
    OPXComponentPool pools[OPX_MAX_COMPONENTS];
    uint64_t         componentMask[OPX_MAX_ENTITIES]; // which components each entity has
    bool             alive[OPX_MAX_ENTITIES];
    uint32_t         freeList[OPX_MAX_ENTITIES];
    uint32_t         freeCount;
    uint32_t         entityCount;
    OPXComponentID   nextComponentID;
} OPXWorld;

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

#endif // OPXIUM_ECS_H
