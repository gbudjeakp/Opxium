// Lesson 10: Memory
//
// Local variables live on the "stack" and vanish when their function returns.
// When you need memory that lasts, or whose size you only know while the program runs,
// you ask for it from the "heap" with malloc, and give it back with free.

#include <stdio.h>
#include <stdlib.h>         // malloc, calloc, realloc, free
#include <string.h>
#include "opxium/opxium.h"

typedef struct {
    float x, y;
    int   value;
} Coin;

typedef struct {
    Coin* items;            // points at heap memory
    int   count;
    int   capacity;
} CoinList;

// A growing list: start small, double when full. This is how many engine arrays work.
static bool coinlist_add(CoinList* list, Coin coin) {
    if (list->count == list->capacity) {
        int newCapacity = list->capacity == 0 ? 2 : list->capacity * 2;
        Coin* bigger = realloc(list->items, (size_t)newCapacity * sizeof(Coin));
        if (bigger == NULL) return false;           // out of memory: the old block is still valid
        list->items = bigger;
        list->capacity = newCapacity;
    }
    list->items[list->count++] = coin;
    return true;
}

static void coinlist_free(CoinList* list) {
    free(list->items);
    list->items = NULL;                             // so a second free is harmless
    list->count = list->capacity = 0;
}

int main(void) {
    // Stack: automatic. Heap: you manage it.
    int on_stack = 5;
    int* on_heap = malloc(sizeof(int));             // ask for room for one int
    if (on_heap == NULL) return 1;                  // malloc can fail: always check
    *on_heap = 7;
    printf("stack %d, heap %d\n", on_stack, *on_heap);
    free(on_heap);                                  // give it back, exactly once

    // An array whose size is decided at run time. calloc also fills it with zeros.
    int tileCount = 6;
    float* heights = calloc((size_t)tileCount, sizeof(float));
    if (heights == NULL) return 1;
    for (int i = 0; i < tileCount; i++) heights[i] = (float)i * 0.5f;
    printf("heights: %.1f %.1f %.1f ... %.1f\n", heights[0], heights[1], heights[2], heights[tileCount - 1]);
    free(heights);

    // A list that grows
    CoinList coins = {0};
    for (int i = 0; i < 5; i++) {
        Coin c = {.x = (float)i, .y = 2.0f * (float)i, .value = 10 * (i + 1)};
        if (!coinlist_add(&coins, c)) break;
        printf("added coin %d: count %d, capacity %d\n", i, coins.count, coins.capacity);
    }
    int total = 0;
    for (int i = 0; i < coins.count; i++) total += coins.items[i].value;
    printf("total value: %d\n", total);
    coinlist_free(&coins);

    // The engine follows the same rules: create allocates, destroy frees.
    OPXTilemap map;
    if (opx_tilemap_create(&map, 100, 100, 16.0f)) {
        printf("a 100 x 100 map holds %d tiles using %zu bytes\n", map.width * map.height,
               (size_t)(map.width * map.height) * sizeof(OPXTile));
        opx_tilemap_destroy(&map);                  // forget this and it is a "memory leak"
    }

    // Copying memory: memcpy copies bytes, memset fills them.
    int a[4] = {1, 2, 3, 4}, b[4];
    memcpy(b, a, sizeof(a));
    memset(a, 0, sizeof(a));
    printf("b = %d %d %d %d, a = %d %d %d %d\n", b[0], b[1], b[2], b[3], a[0], a[1], a[2], a[3]);

    return 0;
}

// The three classic mistakes (never do these):
//   - use after free:  free(p); *p = 1;        // p points at memory that is no longer yours
//   - double free:     free(p); free(p);       // corrupts the heap
//   - leak:            p = malloc(...); p = NULL;   // nobody can free it any more
//
// Your turn:
//   1. Change the loop to add 20 coins. Watch the capacity double: 2, 4, 8, 16, 32.
//   2. Remove the call to coinlist_free and run:  make lesson N=10 SANITIZE=1
//      On Linux the sanitizer reports the leak and where the memory was allocated.
//      On macOS it does not check for leaks; run the built program under the `leaks`
//      tool instead:  leaks --atExit -- ./build/bin/lessons/10-memory
