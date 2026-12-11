#include "opxium/ecs.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

void opx_world_init(OPXWorld* world) {
    memset(world, 0, sizeof(OPXWorld));
    for (uint32_t i = 0; i < OPX_MAX_ENTITIES; i++)
        world->freeList[i] = OPX_MAX_ENTITIES - 1 - i;
    world->freeCount = OPX_MAX_ENTITIES;
}

void opx_world_destroy(OPXWorld* world) {
    for (int i = 0; i < OPX_MAX_COMPONENTS; i++) {
        if (world->pools[i].registered)
            free(world->pools[i].data);
    }
    memset(world, 0, sizeof(OPXWorld));
}

OPXEntity opx_entity_create(OPXWorld* world) {
    if (world->freeCount == 0) {
        fprintf(stderr, "[Opxium ECS] Entity limit reached (%u)\n", OPX_MAX_ENTITIES);
        return OPX_INVALID_ENTITY;
    }
    OPXEntity e = world->freeList[--world->freeCount];
    world->alive[e] = true;
    world->componentMask[e] = 0;
    world->entityCount++;
    return e;
}

void opx_entity_destroy(OPXWorld* world, OPXEntity entity) {
    if (!world->alive[entity]) return;
    // Remove all components
    for (OPXComponentID id = 0; id < world->nextComponentID; id++) {
        if (opx_component_has(world, entity, id))
            opx_component_remove(world, entity, id);
    }
    world->alive[entity] = false;
    world->freeList[world->freeCount++] = entity;
    world->entityCount--;
}

bool opx_entity_alive(OPXWorld* world, OPXEntity entity) {
    return entity < OPX_MAX_ENTITIES && world->alive[entity];
}

OPXComponentID opx_component_register(OPXWorld* world, size_t componentSize) {
    OPXComponentID id = world->nextComponentID++;
    OPXComponentPool* pool = &world->pools[id];
    pool->data = malloc(componentSize * OPX_MAX_ENTITIES);
    pool->componentSize = componentSize;
    pool->count = 0;
    pool->registered = true;
    memset(pool->sparse, 0xFF, sizeof(pool->sparse)); // 0xFFFFFFFF = no entry
    return id;
}

void* opx_component_add(OPXWorld* world, OPXEntity entity, OPXComponentID id) {
    OPXComponentPool* pool = &world->pools[id];
    if (!pool->registered || opx_component_has(world, entity, id)) return NULL;

    uint32_t denseIdx = pool->count++;
    pool->sparse[entity] = denseIdx;
    pool->dense[denseIdx] = entity;
    world->componentMask[entity] |= (1ULL << id);

    void* ptr = (uint8_t*)pool->data + denseIdx * pool->componentSize;
    memset(ptr, 0, pool->componentSize);
    return ptr;
}

void* opx_component_get(OPXWorld* world, OPXEntity entity, OPXComponentID id) {
    OPXComponentPool* pool = &world->pools[id];
    if (!opx_component_has(world, entity, id)) return NULL;
    uint32_t denseIdx = pool->sparse[entity];
    return (uint8_t*)pool->data + denseIdx * pool->componentSize;
}

void opx_component_remove(OPXWorld* world, OPXEntity entity, OPXComponentID id) {
    OPXComponentPool* pool = &world->pools[id];
    if (!opx_component_has(world, entity, id)) return;

    uint32_t denseIdx = pool->sparse[entity];
    uint32_t lastIdx  = pool->count - 1;

    if (denseIdx != lastIdx) {
        // Swap with last element to keep dense array packed
        OPXEntity lastEntity = pool->dense[lastIdx];
        memcpy((uint8_t*)pool->data + denseIdx * pool->componentSize,
               (uint8_t*)pool->data + lastIdx  * pool->componentSize,
               pool->componentSize);
        pool->dense[denseIdx] = lastEntity;
        pool->sparse[lastEntity] = denseIdx;
    }

    pool->sparse[entity] = 0xFFFFFFFF;
    pool->count--;
    world->componentMask[entity] &= ~(1ULL << id);
}

bool opx_component_has(OPXWorld* world, OPXEntity entity, OPXComponentID id) {
    return (world->componentMask[entity] & (1ULL << id)) != 0;
}

void opx_world_each(OPXWorld* world, uint64_t mask, OPXSystemFn fn, void* userData) {
    for (uint32_t e = 0; e < OPX_MAX_ENTITIES; e++) {
        if (!world->alive[e]) continue;
        if ((world->componentMask[e] & mask) != mask) continue;
        if (!fn(world, e, userData)) break;
    }
}

uint64_t opx_mask(int id0, int id1, int id2, int id3,
                  int id4, int id5, int id6, int id7) {
    uint64_t m = 0;
    int ids[] = {id0, id1, id2, id3, id4, id5, id6, id7};
    for (int i = 0; i < 8; i++)
        if (ids[i] >= 0) m |= (1ULL << ids[i]);
    return m;
}

// ── Registered systems ────────────────────────────────────────────────────────

int opx_system_add(OPXWorld* world, OPXSystemPhase phase, uint64_t componentMask,
                   OPXSystemUpdateFn fn, void* userData) {
    if (!fn || phase < 0 || phase >= OPX_PHASE_COUNT || world->systemCount >= OPX_MAX_SYSTEMS)
        return -1;

    int id = (int)world->systemCount++;
    world->systems[id] = (OPXSystem){fn, userData, componentMask, phase, true};
    return id;
}

void opx_system_set_enabled(OPXWorld* world, int systemId, bool enabled) {
    if (systemId >= 0 && (uint32_t)systemId < world->systemCount)
        world->systems[systemId].enabled = enabled;
}

void opx_world_run_systems(OPXWorld* world, OPXSystemPhase phase, float dt) {
    for (uint32_t s = 0; s < world->systemCount; s++) {
        const OPXSystem system = world->systems[s];
        if (!system.enabled || system.phase != phase) continue;

        for (uint32_t e = 0; e < OPX_MAX_ENTITIES; e++) {
            if (!world->alive[e] || (world->componentMask[e] & system.mask) != system.mask) continue;
            system.fn(world, e, dt, system.userData);
        }
    }
}
