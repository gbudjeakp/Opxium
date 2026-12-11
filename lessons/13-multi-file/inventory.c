// inventory.c: how the inventory module works.

#include "inventory.h"
#include <stdio.h>
#include <string.h>

// static: only this file can see it. Helpers stay private.
static Slot* find_slot(Inventory* inv, const char* name) {
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        if (inv->slots[i].count > 0 && strcmp(inv->slots[i].name, name) == 0) return &inv->slots[i];
    }
    return NULL;
}

void inventory_init(Inventory* inv) {
    memset(inv, 0, sizeof(*inv));
}

bool inventory_add(Inventory* inv, const char* name, int count) {
    Slot* existing = find_slot(inv, name);
    if (existing != NULL) {
        existing->count += count;
        return true;
    }
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        if (inv->slots[i].count == 0) {                 // an empty slot
            snprintf(inv->slots[i].name, sizeof(inv->slots[i].name), "%s", name);
            inv->slots[i].count = count;
            return true;
        }
    }
    return false;                                       // full
}

int inventory_count(const Inventory* inv, const char* name) {
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        if (inv->slots[i].count > 0 && strcmp(inv->slots[i].name, name) == 0) return inv->slots[i].count;
    }
    return 0;
}

void inventory_print(const Inventory* inv) {
    for (int i = 0; i < INVENTORY_SLOTS; i++) {
        if (inv->slots[i].count > 0) printf("  %-8s x%d\n", inv->slots[i].name, inv->slots[i].count);
    }
}
