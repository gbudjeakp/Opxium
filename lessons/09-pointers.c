// Lesson 9: Pointers
//
// A pointer is a variable that holds the ADDRESS of another variable: where it lives in
// memory. Pointers sound scary and are really just "a way to point at something".
// They are how a function changes the caller's data, and how the engine hands you things.

#include <stdio.h>
#include <stddef.h>
#include "opxium/opxium.h"

typedef struct {
    int health;
    float x, y;
} Hero;

// A pointer parameter lets the function change the original.
static void heal(int* health, int amount) {
    *health += amount;                  // *p means "the thing p points at"
}

// With a struct pointer we reach fields with -> (an arrow instead of a dot).
static void move_hero(Hero* hero, float dx, float dy) {
    hero->x += dx;
    hero->y += dy;
}

// const says "I will only look, not change".
static void print_hero(const Hero* hero) {
    printf("hero at (%.1f, %.1f), health %d\n", hero->x, hero->y, hero->health);
}

// A function can say "nothing" by returning NULL (a pointer that points nowhere).
static Hero* find_weakest(Hero* heroes, int count) {
    if (count <= 0) return NULL;
    Hero* weakest = &heroes[0];
    for (int i = 1; i < count; i++) {
        if (heroes[i].health < weakest->health) weakest = &heroes[i];
    }
    return weakest;
}

int main(void) {
    int health = 40;
    int* p = &health;                   // & means "the address of"
    printf("health = %d, *p = %d\n", health, *p);

    *p = 55;                            // change health THROUGH the pointer
    printf("after *p = 55, health = %d\n", health);

    heal(&health, 20);                  // give the function the address, so it can change it
    printf("after heal, health = %d\n", health);

    Hero hero = {.health = 100, .x = 1.0f, .y = 1.0f};
    move_hero(&hero, 2.5f, -1.0f);
    print_hero(&hero);

    // Arrays and pointers are close relatives: an array's name acts like a pointer to element 0.
    Hero party[3] = {{.health = 70}, {.health = 25}, {.health = 90}};
    Hero* weakest = find_weakest(party, 3);
    if (weakest != NULL) {              // ALWAYS check a pointer that might be NULL
        printf("the weakest hero has %d health\n", weakest->health);
        weakest->health += 50;          // changes the one inside the array
    }
    printf("party health: %d %d %d\n", party[0].health, party[1].health, party[2].health);

    // Walking an array with a pointer:
    int numbers[4] = {10, 20, 30, 40};
    int sum = 0;
    for (int* it = numbers; it < numbers + 4; it++) sum += *it;
    printf("sum via pointer = %d\n", sum);

    // This is how the engine gives you a tile: a pointer into the map's own memory.
    OPXTilemap map;
    if (opx_tilemap_create(&map, 4, 4, 16.0f)) {
        OPXTile* tile = opx_tilemap_at(&map, 2, 1);      // pointer to tile (2, 1)
        tile->height = 3;                                // edit the map directly
        printf("tile (2,1) now has height %d\n", opx_tilemap_at(&map, 2, 1)->height);

        OPXTile* outside = opx_tilemap_at(&map, 9, 9);   // off the map: the engine returns NULL
        printf("tile (9,9) is %s\n", outside == NULL ? "NULL (not on the map)" : "there");
        opx_tilemap_destroy(&map);
    }

    return 0;
}

// Your turn:
//   1. Write  static void swap(int* a, int* b)  and use it to swap two variables.
//   2. Write  static void reset_hero(Hero* h)  that sets health to 100 and x, y to 0.
//   3. Read it carefully: why does heal(health, 20) (no &) not compile?
