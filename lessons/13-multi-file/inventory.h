// inventory.h: the PUBLIC face of the inventory module.
// A header says what a module offers; the .c file holds how it works.

#ifndef INVENTORY_H     // an "include guard": stops this file being pasted in twice
#define INVENTORY_H

#include <stdbool.h>

#define INVENTORY_SLOTS 4

typedef struct {
    char name[16];
    int  count;
} Slot;

typedef struct {
    Slot slots[INVENTORY_SLOTS];
} Inventory;

// Starts with every slot empty.
void inventory_init(Inventory* inv);

// Adds `count` of `name`. Stacks with an existing slot. Returns false if there is no room.
bool inventory_add(Inventory* inv, const char* name, int count);

// How many of `name` do we hold? 0 if none.
int inventory_count(const Inventory* inv, const char* name);

// Prints the contents.
void inventory_print(const Inventory* inv);

#endif // INVENTORY_H
