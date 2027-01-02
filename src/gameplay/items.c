#include "opxium/items.h"
#include <cJSON.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ── Kinds of things ───────────────────────────────────────────────────────────

const OPXItemDef* opx_items_find(const OPXItems* items, const char* id) {
    for (int i = 0; items && id && i < items->count; i++)
        if (strcmp(items->defs[i].id, id) == 0) return &items->defs[i];
    return NULL;
}

bool opx_items_add(OPXItems* items, const OPXItemDef* def) {
    if (!def->id[0]) return false;
    OPXItemDef* there = (OPXItemDef*)opx_items_find(items, def->id);
    if (there) { *there = *def; return true; }
    if (items->count == items->capacity) {
        const int bigger = items->capacity ? items->capacity * 2 : 32;
        OPXItemDef* grown = realloc(items->defs, sizeof(*grown) * (size_t)bigger);
        if (!grown) return false;
        items->defs = grown;
        items->capacity = bigger;
    }
    items->defs[items->count++] = *def;
    return true;
}

double opx_item_number(const OPXItemDef* def, const char* field, double fallback) {
    const cJSON* v = def && def->json ? cJSON_GetObjectItemCaseSensitive((const cJSON*)def->json, field) : NULL;
    return cJSON_IsNumber(v) ? v->valuedouble : cJSON_IsBool(v) ? (double)cJSON_IsTrue(v) : fallback;
}

const char* opx_item_string(const OPXItemDef* def, const char* field, const char* fallback) {
    const cJSON* v = def && def->json ? cJSON_GetObjectItemCaseSensitive((const cJSON*)def->json, field) : NULL;
    return cJSON_IsString(v) ? v->valuestring : fallback;
}

bool opx_items_parse(OPXItems* items, const char* json) {
    cJSON* root = cJSON_Parse(json);
    if (!cJSON_IsObject(root) || items->fileCount == (int)(sizeof(items->files) / sizeof(items->files[0]))) {
        fprintf(stderr, root ? "[Opxium Items] Needs an object of items, and no more than 8 files\n"
                             : "[Opxium Items] Not valid JSON\n");
        cJSON_Delete(root);
        return false;
    }
    items->files[items->fileCount++] = root;   // the kinds point into it
    const cJSON* entry;
    cJSON_ArrayForEach(entry, root) {
        if (!cJSON_IsObject(entry) || !entry->string[0] || strlen(entry->string) >= OPX_ITEM_ID) {
            fprintf(stderr, "[Opxium Items] \"%s\" is left out: an id of 1 to %d letters, and {...}\n", entry->string, OPX_ITEM_ID - 1);
            continue;
        }
        OPXItemDef def = {.json = entry};
        snprintf(def.id, sizeof(def.id), "%s", entry->string);
        snprintf(def.name, sizeof(def.name), "%s", opx_item_string(&def, "name", entry->string));
        def.stack  = (int)opx_clamp((float)opx_item_number(&def, "stack", 1), 1, 1e6f);
        def.w      = (int)opx_clamp((float)opx_item_number(&def, "w", 1), 1, 64);
        def.h      = (int)opx_clamp((float)opx_item_number(&def, "h", 1), 1, 64);
        def.price  = opx_item_number(&def, "price", 0);
        def.weight = opx_item_number(&def, "weight", 0);
        if (!opx_items_add(items, &def)) return false;
    }
    return true;
}

bool opx_items_load(OPXItems* items, const OPXProject* project, const char* file) {
    char* text = opx_project_read_file(project, OPX_DIR_ASSETS, file, NULL);
    if (!text) {
        fprintf(stderr, "[Opxium Items] assets/%s not found\n", file);
        return false;
    }
    const bool ok = opx_items_parse(items, text);
    free(text);
    return ok;
}

void opx_items_free(OPXItems* items) {
    for (int i = 0; i < items->fileCount; i++) cJSON_Delete(items->files[i]);
    free(items->defs);
    memset(items, 0, sizeof(*items));
}

// ── Bags ──────────────────────────────────────────────────────────────────────

OPXBag opx_bag_make(const OPXItems* items, int slots) {
    OPXBag bag = {.items = items};
    bag.slots = slots > 0 ? calloc((size_t)slots, sizeof(OPXItem)) : NULL;
    bag.slotCount = bag.slots ? slots : 0;
    return bag;
}

OPXBag opx_bag_make_grid(const OPXItems* items, int w, int h) {
    OPXBag bag = opx_bag_make(items, w > 0 && h > 0 ? w * h : 0);
    bag.gridW = w;
    return bag;
}

void opx_bag_free(OPXBag* bag) {
    free(bag->slots);
    bag->slots = NULL;
    bag->slotCount = 0;
}

static bool empty(const OPXItem* item) { return item->count <= 0 || !item->id[0]; }

static int stack_of(const OPXBag* bag, const char* id) {
    const OPXItemDef* def = opx_items_find(bag->items, id);
    return def && def->stack > 1 ? def->stack : 1;
}

static void size_of(const OPXBag* bag, const char* id, int* w, int* h) {
    const OPXItemDef* def = opx_items_find(bag->items, id);
    *w = def && def->w > 1 ? def->w : 1;
    *h = def && def->h > 1 ? def->h : 1;
}

static bool same_kind(const OPXItem* a, const OPXItem* b) {
    if (strcmp(a->id, b->id) != 0 || strcmp(a->label, b->label) != 0) return false;
    for (int i = 0; i < OPX_ITEM_VALUES; i++)
        if (a->values[i] != b->values[i]) return false;
    return true;
}

static bool has_room(const OPXBag* bag, int slot, const char* id, int ignore) {
    if (bag->gridW <= 0) return slot == ignore || empty(&bag->slots[slot]);
    int w, h;
    size_of(bag, id, &w, &h);
    const int x = slot % bag->gridW, y = slot / bag->gridW;
    if (x + w > bag->gridW || y + h > bag->slotCount / bag->gridW) return false;
    for (int i = 0; i < bag->slotCount; i++) {
        if (i == ignore || empty(&bag->slots[i])) continue;
        int ow, oh;
        size_of(bag, bag->slots[i].id, &ow, &oh);
        const int ox = i % bag->gridW, oy = i / bag->gridW;
        if (x < ox + ow && ox < x + w && y < oy + oh && oy < y + h) return false;
    }
    return true;
}

static bool allowed(const OPXBag* bag, int slot, const OPXItem* item) {
    return !bag->rule || bag->rule(bag->game, bag, slot, item);
}

static void tell(OPXBag* bag, int slot) {
    if (bag->changed) bag->changed(bag->game, bag, slot);
}

static bool in_bag(const OPXBag* bag, int slot) { return slot >= 0 && slot < bag->slotCount; }

bool opx_bag_fits(const OPXBag* bag, int slot, const OPXItem* item, int ignore) {
    return in_bag(bag, slot) && !empty(item) && item->count <= stack_of(bag, item->id) &&
           has_room(bag, slot, item->id, ignore) && allowed(bag, slot, item);
}

int opx_bag_slot_at(const OPXBag* bag, int cell) {
    if (!in_bag(bag, cell)) return -1;
    if (bag->gridW <= 0) return empty(&bag->slots[cell]) ? -1 : cell;
    const int x = cell % bag->gridW, y = cell / bag->gridW;
    for (int i = 0; i <= cell; i++) {
        if (empty(&bag->slots[i])) continue;
        int w, h;
        size_of(bag, bag->slots[i].id, &w, &h);
        const int ox = i % bag->gridW, oy = i / bag->gridW;
        if (x >= ox && x < ox + w && y >= oy && y < oy + h) return i;
    }
    return -1;
}

int opx_bag_put(OPXBag* bag, const OPXItem* item) {
    if (empty(item)) return 0;
    OPXItem rest = *item;
    const OPXItemDef* def = opx_items_find(bag->items, rest.id);
    if (!def) {
        fprintf(stderr, "[Opxium Items] There is no item \"%s\"\n", rest.id);
        return rest.count;
    }
    const int stack = def->stack > 1 ? def->stack : 1;
    for (int pass = 0; pass < 2; pass++) {   // onto stacks, then into empty slots
        for (int i = 0; i < bag->slotCount && rest.count > 0; i++) {
            OPXItem* there = &bag->slots[i];
            const bool onto = !empty(there);
            if (onto != (pass == 0) || (onto ? !same_kind(there, &rest) : !has_room(bag, i, rest.id, -1))) continue;
            OPXItem would = rest;
            const int had = onto ? there->count : 0;
            would.count = had + (rest.count < stack - had ? rest.count : stack - had);
            // A rule about weight may allow some of them
            while (would.count > had && !allowed(bag, i, &would)) would.count--;
            if (would.count <= had) continue;
            rest.count -= would.count - had;
            *there = would;
            tell(bag, i);
        }
    }
    return rest.count;
}

int opx_bag_add(OPXBag* bag, const char* id, int count) {
    OPXItem item = {.count = count};
    if (!id || strlen(id) >= sizeof(item.id)) return count > 0 ? count : 0;
    snprintf(item.id, sizeof(item.id), "%s", id);
    return opx_bag_put(bag, &item);
}

bool opx_bag_set(OPXBag* bag, int slot, const OPXItem* item) {
    if (!in_bag(bag, slot)) return false;
    if (item && !empty(item)) {
        if (!opx_items_find(bag->items, item->id) || !opx_bag_fits(bag, slot, item, slot)) return false;
        bag->slots[slot] = *item;
    } else {
        memset(&bag->slots[slot], 0, sizeof(OPXItem));
    }
    tell(bag, slot);
    return true;
}

OPXItem opx_bag_take_slot(OPXBag* bag, int slot, int count) {
    OPXItem taken = {0};
    if (!in_bag(bag, slot) || empty(&bag->slots[slot]) || count <= 0) return taken;
    OPXItem* there = &bag->slots[slot];
    taken = *there;
    if (taken.count > count) taken.count = count;
    there->count -= taken.count;
    if (there->count == 0) memset(there, 0, sizeof(*there));
    tell(bag, slot);
    return taken;
}

int opx_bag_take(OPXBag* bag, const char* id, int count) {
    int taken = 0;
    for (int i = bag->slotCount - 1; id && i >= 0 && taken < count; i--)   // the last stack is the one not full
        if (!empty(&bag->slots[i]) && strcmp(bag->slots[i].id, id) == 0) taken += opx_bag_take_slot(bag, i, count - taken).count;
    return taken;
}

int opx_bag_count(const OPXBag* bag, const char* id) {
    int count = 0;
    for (int i = 0; id && i < bag->slotCount; i++)
        if (!empty(&bag->slots[i]) && strcmp(bag->slots[i].id, id) == 0) count += bag->slots[i].count;
    return count;
}

double opx_bag_weight(const OPXBag* bag) {
    double weight = 0;
    for (int i = 0; i < bag->slotCount; i++) {
        const OPXItemDef* def = empty(&bag->slots[i]) ? NULL : opx_items_find(bag->items, bag->slots[i].id);
        if (def) weight += def->weight * bag->slots[i].count;
    }
    return weight;
}

bool opx_bag_move(OPXBag* from, int a, OPXBag* to, int b, int count) {
    if (!in_bag(from, a) || !in_bag(to, b) || empty(&from->slots[a]) || (from == to && a == b)) return false;
    OPXItem* source = &from->slots[a];
    OPXItem* target = &to->slots[b];
    const OPXItem wasA = *source, wasB = *target;
    if (count <= 0 || count > wasA.count) count = wasA.count;
    const bool onto = !empty(target) && same_kind(source, target);
    const bool swap = !empty(target) && !onto;
    if (swap && count < wasA.count) return false;   // nowhere for the rest

    OPXItem moved = wasA;
    moved.count = count;
    if (onto) {
        const int room = stack_of(to, wasB.id) - wasB.count;
        if (moved.count > room) moved.count = room;
        if (moved.count <= 0) return false;
    } else if (moved.count > stack_of(to, moved.id)) {
        return false;
    }
    // Taken out first, so the rules and the room see the bags as they will be
    source->count -= moved.count;
    if (source->count == 0) memset(source, 0, sizeof(*source));
    bool ok;
    if (onto) {
        OPXItem would = wasB;
        would.count += moved.count;
        target->count = 0;
        ok = allowed(to, b, &would);
        *target = would;
    } else {
        memset(target, 0, sizeof(*target));
        ok = opx_bag_fits(to, b, &moved, -1);
        if (ok) *target = moved;
        if (ok && swap) {
            ok = opx_bag_fits(from, a, &wasB, -1);
            if (ok) *source = wasB;
        }
    }
    if (!ok) {
        *source = wasA;
        *target = wasB;
        return false;
    }
    tell(from, a);
    tell(to, b);
    return true;
}

// The order of the kinds, for sorting; qsort has no way to pass it
typedef struct { OPXItem item; int kind, seq; } Sorted;

static int by_kind(const void* pa, const void* pb) {
    const Sorted* a = pa;
    const Sorted* b = pb;
    if (a->kind != b->kind) return a->kind < b->kind ? -1 : 1;
    if (a->item.count != b->item.count) return a->item.count > b->item.count ? -1 : 1;
    return (a->seq > b->seq) - (a->seq < b->seq);
}

bool opx_bag_sort(OPXBag* bag, int (*compare)(const void*, const void*)) {
    const size_t n = (size_t)bag->slotCount;
    if (n == 0) return true;
    OPXItem* was = malloc(sizeof(OPXItem) * n);
    Sorted* list = malloc(sizeof(Sorted) * n);
    if (!was || !list) { free(was); free(list); return false; }
    memcpy(was, bag->slots, sizeof(OPXItem) * n);

    int count = 0;
    for (size_t i = 0; i < n; i++) {
        OPXItem item = was[i];
        if (empty(&item)) continue;
        const OPXItemDef* def = opx_items_find(bag->items, item.id);
        const int stack = stack_of(bag, item.id);
        for (int k = 0; k < count && item.count > 0; k++) {   // join it with one before
            OPXItem* before = &list[k].item;
            if (!same_kind(before, &item) || before->count >= stack) continue;
            const int more = item.count < stack - before->count ? item.count : stack - before->count;
            before->count += more;
            item.count -= more;
        }
        if (item.count > 0) { list[count] = (Sorted){item, def ? (int)(def - bag->items->defs) : INT_MAX, count}; count++; }
    }
    // OPXItem is the first thing in Sorted, so the game's compare can be given these as they are
    qsort(list, (size_t)count, sizeof(Sorted), compare ? compare : by_kind);

    memset(bag->slots, 0, sizeof(OPXItem) * n);
    bool ok = true;
    for (int i = 0; ok && i < count; i++) {
        ok = false;
        for (int slot = 0; !ok && slot < bag->slotCount; slot++)
            if (empty(&bag->slots[slot]) && opx_bag_fits(bag, slot, &list[i].item, -1)) {
                bag->slots[slot] = list[i].item;
                ok = true;
            }
    }
    if (!ok) memcpy(bag->slots, was, sizeof(OPXItem) * n);
    for (int i = 0; ok && i < bag->slotCount; i++)
        if (was[i].count != bag->slots[i].count || !same_kind(&was[i], &bag->slots[i])) tell(bag, i);
    free(was);
    free(list);
    return ok;
}

void opx_bag_save(const OPXBag* bag, OPXSave* save, const char* prefix) {
    if (!save) return;
    if (!prefix) prefix = "";
    char key[128];
    int written = 0;
    for (int i = 0; i < bag->slotCount; i++) {
        const OPXItem* item = &bag->slots[i];
        if (empty(item)) continue;
        double numbers[2 + OPX_ITEM_VALUES] = {i, item->count};
        memcpy(numbers + 2, item->values, sizeof(item->values));
        snprintf(key, sizeof(key), "%s%d.id", prefix, written);
        opx_save_set_string(save, key, item->id);
        snprintf(key, sizeof(key), "%s%d.label", prefix, written);
        if (item->label[0]) opx_save_set_string(save, key, item->label);
        snprintf(key, sizeof(key), "%s%d.numbers", prefix, written);
        opx_save_set_numbers(save, key, numbers, 2 + OPX_ITEM_VALUES);
        written++;
    }
    snprintf(key, sizeof(key), "%scount", prefix);
    opx_save_set_number(save, key, written);
}

void opx_bag_load(OPXBag* bag, const OPXSave* save, const char* prefix) {
    if (!save) return;
    if (!prefix) prefix = "";
    char key[128];
    snprintf(key, sizeof(key), "%scount", prefix);
    const int count = (int)opx_save_number(save, key, 0);
    if (bag->slotCount > 0) memset(bag->slots, 0, sizeof(OPXItem) * (size_t)bag->slotCount);
    for (int i = 0; i < count; i++) {
        OPXItem item = {0};
        double numbers[2 + OPX_ITEM_VALUES];
        snprintf(key, sizeof(key), "%s%d.numbers", prefix, i);
        if (opx_save_numbers(save, key, numbers, 2 + OPX_ITEM_VALUES) != 2 + OPX_ITEM_VALUES) continue;
        snprintf(key, sizeof(key), "%s%d.id", prefix, i);
        snprintf(item.id, sizeof(item.id), "%s", opx_save_string(save, key, ""));
        snprintf(key, sizeof(key), "%s%d.label", prefix, i);
        snprintf(item.label, sizeof(item.label), "%s", opx_save_string(save, key, ""));
        item.count = numbers[1] > 0 && numbers[1] < INT_MAX ? (int)numbers[1] : 0;
        memcpy(item.values, numbers + 2, sizeof(item.values));
        if (empty(&item) || !opx_items_find(bag->items, item.id)) continue;
        // In its own slot; if the game has changed and it cannot be there, wherever there is room.
        // The rules are not asked about what the player already had.
        const int slot = numbers[0] >= 0 && numbers[0] < bag->slotCount ? (int)numbers[0] : -1;
        if (slot >= 0 && has_room(bag, slot, item.id, -1) && item.count <= stack_of(bag, item.id)) bag->slots[slot] = item;
        else if (opx_bag_put(bag, &item) > 0) fprintf(stderr, "[Opxium Items] No room for all of \"%s\" from the save\n", item.id);
    }
    for (int i = 0; i < bag->slotCount; i++) tell(bag, i);
}

// ── Loot ──────────────────────────────────────────────────────────────────────

static void drop(OPXRandom* rng, const OPXLoot* l, OPXItem* out, int most, int* count) {
    if (!l->id || *count >= most) return;
    OPXItem* item = &out[(*count)++];
    memset(item, 0, sizeof(*item));
    snprintf(item->id, sizeof(item->id), "%s", l->id);
    const int min = l->min > 0 ? l->min : 1;
    item->count = l->max > min ? opx_random_int(rng, min, l->max) : min;
}

int opx_loot_roll(OPXRandom* rng, const OPXLoot* table, int entries, int rolls, bool noDoubles, OPXItem* out, int most) {
    if (!rng) rng = opx_rand_shared();
    int count = 0;
    for (int i = 0; i < entries; i++)
        if (table[i].always) drop(rng, &table[i], out, most, &count);
    float* weights = entries > 0 ? malloc(sizeof(float) * (size_t)entries) : NULL;
    if (!weights) return count;
    for (int i = 0; i < entries; i++) weights[i] = table[i].always ? 0.0f : table[i].weight;
    for (int r = 0; r < rolls; r++) {
        const int i = opx_random_weighted(rng, weights, entries);
        if (i < 0) break;
        drop(rng, &table[i], out, most, &count);
        if (noDoubles && table[i].id) weights[i] = 0.0f;   // drawing nothing may happen again
    }
    free(weights);
    return count;
}
