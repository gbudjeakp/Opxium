// Lesson 13: Several files
//
// Real programs are split across many files. This lesson is a FOLDER of three:
//
//   inventory.h   what the inventory module offers (the "interface")
//   inventory.c   how it works (the "implementation")
//   main.c        this file: uses the module by including its header
//
// Each .c file is compiled separately into an "object file", then the linker joins them.
// That is exactly what `make` does for your game: every .c under scripts/ and ui/ is
// compiled on its own, then everything is linked with the engine library.
//
// Run it:   make lesson N=13

#include <stdio.h>
#include "inventory.h"      // quotes mean "a file of ours"; <angle brackets> mean "from the system"

int main(void) {
    Inventory bag;
    inventory_init(&bag);

    inventory_add(&bag, "coin", 5);
    inventory_add(&bag, "key", 1);
    inventory_add(&bag, "coin", 3);          // stacks onto the existing coin slot
    inventory_add(&bag, "gem", 2);
    inventory_add(&bag, "potion", 1);

    printf("bag contents:\n");
    inventory_print(&bag);

    printf("coins: %d, gems: %d, apples: %d\n",
           inventory_count(&bag, "coin"), inventory_count(&bag, "gem"), inventory_count(&bag, "apple"));

    // The bag has 4 slots and 4 different items, so a fifth kind does not fit.
    if (!inventory_add(&bag, "scroll", 1)) printf("the bag is full\n");

    return 0;
}

// Why bother?
//   - Each file is small enough to understand.
//   - Changing inventory.c only recompiles that one file.
//   - Other code can only use what the header promises, so the inside can change freely.
//
// Your turn:
//   1. Add  bool inventory_remove(Inventory* inv, const char* name, int count)  to the
//      header and the .c file, then use it in main.c.
//   2. Try calling find_slot from main.c. The linker says it cannot find it: it is static.
