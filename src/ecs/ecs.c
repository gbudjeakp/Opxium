#include "opxium/ecs.h"
#include "opxium/jobs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Makes room for `needed` items of `size` bytes, at least doubling so growing stays cheap on
// average. New room is zeroed. Returns false and changes nothing when memory runs out.
static bool reserve(void* arrayPtr, uint32_t* capacity, uint32_t needed, size_t size) {
    if (needed <= *capacity) return true;
    uint32_t bigger = *capacity ? *capacity : 64;
    while (bigger < needed) bigger = bigger > UINT32_MAX / 2 ? UINT32_MAX : bigger * 2;

    void* old;
    memcpy(&old, arrayPtr, sizeof(old));
    uint8_t* grown = realloc(old, (size_t)bigger * size);
    if (!grown) {
        fprintf(stderr, "[Opxium ECS] Out of memory\n");
        return false;
    }
    memset(grown + (size_t)*capacity * size, 0, (size_t)(bigger - *capacity) * size);
    memcpy(arrayPtr, &grown, sizeof(grown));
    *capacity = bigger;
    return true;
}

// ── Entity sets ───────────────────────────────────────────────────────────────

static bool set_add(OPXEntitySet* set, OPXEntity e) {
    if (!reserve(&set->items, &set->capacity, set->count + 1, sizeof(*set->items)) ||
        !reserve(&set->indexOf, &set->indexCapacity, e + 1, sizeof(*set->indexOf)))
        return false;
    set->indexOf[e] = set->count;
    set->items[set->count++] = e;
    return true;
}

// The entity must be in the set. While something walks the set nothing may move, so only a hole
// is left; otherwise the last entity takes the empty place.
static void set_remove(OPXEntitySet* set, OPXEntity e, bool walking) {
    uint32_t i = set->indexOf[e];
    if (walking) {
        set->items[i] = OPX_INVALID_ENTITY;
        set->holes++;
        return;
    }
    OPXEntity last = set->items[--set->count];
    set->items[i] = last;
    set->indexOf[last] = i;
}

static void set_close_holes(OPXEntitySet* set) {
    if (!set->holes) return;
    uint32_t kept = 0;
    for (uint32_t i = 0; i < set->count; i++) {
        OPXEntity e = set->items[i];
        if (e == OPX_INVALID_ENTITY) continue;
        set->items[kept] = e;
        set->indexOf[e] = kept++;
    }
    set->count = kept;
    set->holes = 0;
}

static void set_free(OPXEntitySet* set) {
    free(set->items);
    free(set->indexOf);
}

// ── World and entities ────────────────────────────────────────────────────────

void opx_world_init(OPXWorld* world) {
    memset(world, 0, sizeof(OPXWorld));
}

void opx_world_destroy(OPXWorld* world) {
    for (int i = 0; i < world->nextComponentID; i++) {
        OPXComponentPool* pool = &world->pools[i];
        for (uint32_t p = 0; p < pool->pageCount; p++) free(pool->pages[p]);
        free(pool->pages);
        free(pool->slotOf);
        free(pool->freeSlots);
        set_free(&pool->owners);
    }
    set_free(&world->entities);
    free(world->componentMask);
    free(world->birth);
    free(world->freeList);
    memset(world, 0, sizeof(OPXWorld));
}

// The per-entity arrays always have the same size
static bool reserve_entities(OPXWorld* world, uint32_t needed) {
    uint32_t masks = world->entityCapacity, births = masks, ids = masks;
    if (!reserve(&world->componentMask, &masks, needed, sizeof(*world->componentMask)) ||
        !reserve(&world->birth, &births, needed, sizeof(*world->birth)) ||
        !reserve(&world->freeList, &ids, needed, sizeof(*world->freeList)))
        return false;
    world->entityCapacity = masks;
    return true;
}

OPXEntity opx_entity_create(OPXWorld* world) {
    bool reuse = world->freeCount > 0;
    if (!reuse && (world->entityLimit == OPX_INVALID_ENTITY || !reserve_entities(world, world->entityLimit + 1)))
        return OPX_INVALID_ENTITY;
    OPXEntity e = reuse ? world->freeList[world->freeCount - 1] : world->entityLimit;
    if (!set_add(&world->entities, e)) return OPX_INVALID_ENTITY;

    if (reuse) world->freeCount--;
    else world->entityLimit++;
    world->componentMask[e] = 0;
    world->birth[e] = ++world->births;
    world->entityCount++;
    return e;
}

bool opx_entity_alive(OPXWorld* world, OPXEntity entity) {
    return entity < world->entityLimit && world->birth[entity] != 0;
}

uint64_t opx_entity_birth(OPXWorld* world, OPXEntity entity) {
    return entity < world->entityLimit ? world->birth[entity] : 0;
}

void opx_entity_destroy(OPXWorld* world, OPXEntity entity) {
    if (!opx_entity_alive(world, entity)) return;
    for (OPXComponentID id = 0; id < world->nextComponentID; id++) opx_component_remove(world, entity, id);
    set_remove(&world->entities, entity, world->walking > 0);
    world->birth[entity] = 0;
    world->freeList[world->freeCount++] = entity;   // never more than entityLimit of them
    world->entityCount--;
}

// ── Components ────────────────────────────────────────────────────────────────

OPXComponentID opx_component_register(OPXWorld* world, size_t componentSize) {
    if (world->nextComponentID >= OPX_MAX_COMPONENTS) {
        fprintf(stderr, "[Opxium ECS] Cannot register more than %d component types\n", OPX_MAX_COMPONENTS);
        return OPX_INVALID_COMPONENT;
    }
    OPXComponentID id = world->nextComponentID++;
    world->pools[id].componentSize = componentSize;
    world->pools[id].registered = true;
    return id;
}

static void* slot_data(const OPXComponentPool* pool, uint32_t slot) {
    return pool->pages[slot / OPX_COMPONENT_PAGE] + (size_t)(slot % OPX_COMPONENT_PAGE) * pool->componentSize;
}

// Room for one component: a slot that was given back, or the next new one
static bool take_slot(OPXComponentPool* pool, uint32_t* slot) {
    if (pool->freeSlotCount > 0) {
        *slot = pool->freeSlots[--pool->freeSlotCount];
        return true;
    }
    // Room to give every slot back is made here, so that removing never has to allocate
    if (!reserve(&pool->freeSlots, &pool->freeSlotCapacity, pool->slotCount + 1, sizeof(*pool->freeSlots)))
        return false;
    if (pool->slotCount == pool->pageCount * OPX_COMPONENT_PAGE) {
        uint8_t** pages = realloc(pool->pages, (pool->pageCount + 1) * sizeof(*pages));
        if (pages) pool->pages = pages;
        size_t bytes = pool->componentSize * OPX_COMPONENT_PAGE;
        uint8_t* page = pages ? malloc(bytes ? bytes : 1) : NULL;
        if (!page) {
            fprintf(stderr, "[Opxium ECS] Out of memory\n");
            return false;
        }
        pool->pages[pool->pageCount++] = page;
    }
    *slot = pool->slotCount++;
    return true;
}

void* opx_component_add(OPXWorld* world, OPXEntity entity, OPXComponentID id) {
    if (id >= world->nextComponentID) {
        fprintf(stderr, "[Opxium ECS] Component %d is not registered: call opx_component_register first\n", id);
        return NULL;
    }
    if (!opx_entity_alive(world, entity) || opx_component_has(world, entity, id)) return NULL;

    OPXComponentPool* pool = &world->pools[id];
    uint32_t slot;
    if (!reserve(&pool->slotOf, &pool->slotOfCapacity, entity + 1, sizeof(*pool->slotOf)) ||
        !take_slot(pool, &slot)) return NULL;
    if (!set_add(&pool->owners, entity)) {
        pool->freeSlots[pool->freeSlotCount++] = slot;
        return NULL;
    }
    pool->slotOf[entity] = slot;
    world->componentMask[entity] |= 1ULL << id;

    void* data = slot_data(pool, slot);
    memset(data, 0, pool->componentSize);
    return data;
}

bool opx_component_has(OPXWorld* world, OPXEntity entity, OPXComponentID id) {
    return id < OPX_MAX_COMPONENTS && opx_entity_alive(world, entity) &&
           (world->componentMask[entity] & (1ULL << id)) != 0;
}

void* opx_component_get(OPXWorld* world, OPXEntity entity, OPXComponentID id) {
    if (!opx_component_has(world, entity, id)) return NULL;
    return slot_data(&world->pools[id], world->pools[id].slotOf[entity]);
}

void* opx_component_ensure(OPXWorld* world, OPXEntity entity, OPXComponentID id) {
    void* data = opx_component_get(world, entity, id);
    return data ? data : opx_component_add(world, entity, id);
}

void opx_component_remove(OPXWorld* world, OPXEntity entity, OPXComponentID id) {
    if (!opx_component_has(world, entity, id)) return;
    OPXComponentPool* pool = &world->pools[id];
    set_remove(&pool->owners, entity, world->walking > 0);
    pool->freeSlots[pool->freeSlotCount++] = pool->slotOf[entity];
    world->componentMask[entity] &= ~(1ULL << id);
}

uint32_t opx_component_count(const OPXWorld* world, OPXComponentID id) {
    if (id >= world->nextComponentID) return 0;
    return world->pools[id].owners.count - world->pools[id].owners.holes;
}

// ── Walking over entities ─────────────────────────────────────────────────────

// The shortest list that contains every entity with the whole mask: the owners of its rarest
// component. NULL if a component in the mask does not exist, so nothing can match.
static const OPXEntitySet* smallest_set(const OPXWorld* world, uint64_t mask) {
    const OPXEntitySet* best = &world->entities;
    for (int id = 0; mask >> id; id++) {
        if (mask & (1ULL << id)) {
            if (id >= world->nextComponentID) return NULL;
            if (world->pools[id].owners.count < best->count) best = &world->pools[id].owners;
        }
        if (id == OPX_MAX_COMPONENTS - 1) break;
    }
    return best;
}

static void walk_end(OPXWorld* world) {
    if (--world->walking > 0) return;
    set_close_holes(&world->entities);
    for (int id = 0; id < world->nextComponentID; id++) set_close_holes(&world->pools[id].owners);
}

void opx_world_each(OPXWorld* world, uint64_t mask, OPXSystemFn fn, void* userData) {
    const OPXEntitySet* set = smallest_set(world, mask);
    if (!set) return;
    uint32_t count = set->count;   // what is added during the walk waits for the next one
    world->walking++;
    for (uint32_t i = 0; i < count; i++) {
        OPXEntity e = set->items[i];   // read again every time: the list may have been moved to grow
        if (e == OPX_INVALID_ENTITY || (world->componentMask[e] & mask) != mask) continue;
        if (!fn(world, e, userData)) break;
    }
    walk_end(world);
}

typedef struct { OPXWorld* world; const OPXEntitySet* set; uint64_t mask; OPXParallelFn fn; void* userData; } ParallelWalk;

static void walk_part(int from, int to, void* data) {
    const ParallelWalk* w = data;
    for (int i = from; i < to; i++) {
        const OPXEntity e = w->set->items[i];
        if (e != OPX_INVALID_ENTITY && (w->world->componentMask[e] & w->mask) == w->mask) w->fn(w->world, e, w->userData);
    }
}

void opx_world_each_parallel(OPXWorld* world, uint64_t mask, OPXParallelFn fn, void* userData) {
    ParallelWalk w = {world, smallest_set(world, mask), mask, fn, userData};
    if (!w.set) return;
    world->walking++;
    opx_jobs_for((int)w.set->count, 256, walk_part, &w);
    walk_end(world);
}

uint64_t opx_mask(int id0, int id1, int id2, int id3,
                  int id4, int id5, int id6, int id7) {
    uint64_t m = 0;
    int ids[] = {id0, id1, id2, id3, id4, id5, id6, id7};
    for (int i = 0; i < 8; i++)
        if (ids[i] >= 0 && ids[i] < OPX_MAX_COMPONENTS) m |= (1ULL << ids[i]);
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

typedef struct {
    const OPXSystem* system;
    float            dt;
} SystemRun;

static bool run_system_on(OPXWorld* world, OPXEntity e, void* userData) {
    const SystemRun* run = userData;
    run->system->fn(world, e, run->dt, run->system->userData);
    return true;
}

void opx_world_run_systems(OPXWorld* world, OPXSystemPhase phase, float dt) {
    for (uint32_t s = 0; s < world->systemCount; s++) {
        const OPXSystem system = world->systems[s];
        if (!system.enabled || system.phase != phase) continue;
        SystemRun run = {&system, dt};
        opx_world_each(world, system.mask, run_system_on, &run);
    }
}
