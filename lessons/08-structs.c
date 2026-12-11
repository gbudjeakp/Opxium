// Lesson 8: Structs
//
// A struct groups several variables into one thing. It is how you describe "a hero",
// "a coin" or "a tile" in C.

#include <stdio.h>
#include <string.h>
#include "opxium/opxium.h"

// Define the shape of the group once...
typedef struct {
    char  name[16];
    int   health;
    float x, y;
} Hero;

// ...then you can make as many as you like.
typedef struct {
    Hero  heroes[2];
    int   score;
} Party;

// Functions can take a struct. This receives a COPY (like any other parameter)...
static void print_hero(Hero h) {
    printf("%s at (%.1f, %.1f) with %d health\n", h.name, h.x, h.y, h.health);
}

// ...and this builds and returns one.
static Hero make_hero(const char* name, float x, float y) {
    Hero h = {0};                                   // {0} sets every field to zero
    snprintf(h.name, sizeof(h.name), "%s", name);
    h.health = 100;
    h.x = x;
    h.y = y;
    return h;
}

int main(void) {
    // Set fields one by one with a dot...
    Hero pip;
    memset(&pip, 0, sizeof(pip));
    snprintf(pip.name, sizeof(pip.name), "Pip");   // copy text into a char array
    pip.health = 90;
    pip.x = 4.0f;
    pip.y = 7.5f;
    print_hero(pip);

    // ...or all at once, by name (a "designated initialiser"). Unlisted fields become zero.
    Hero mo = {.name = "Mo", .health = 60, .x = 1.0f};
    print_hero(mo);

    Hero ada = make_hero("Ada", 10.0f, 2.0f);
    print_hero(ada);

    // Structs can contain structs and arrays of structs.
    Party party = {.heroes = {pip, mo}, .score = 0};
    party.heroes[1].health -= 25;                   // reach in with . and []
    for (int i = 0; i < 2; i++) {
        printf("party member %d: %s, health %d\n", i, party.heroes[i].name, party.heroes[i].health);
    }

    // Copying a struct with = copies every field. The copy is independent.
    Hero copy = pip;
    copy.health = 1;
    printf("original health %d, copy health %d\n", pip.health, copy.health);

    // The engine is full of structs. A tile is three small fields:
    OPXTile tile = {.id = 38, .height = 2, .flags = OPX_TILE_BLOCKED};
    printf("tile id %d, height %d, flags %d\n", tile.id, tile.height, tile.flags);

    // Vec2 is a struct too. This one has two names for the same data (a "union"):
    Vec2 v = vec2(3.0f, 4.0f);
    printf("v.x = %.0f and v.v[0] = %.0f are the same box\n", v.x, v.v[0]);

    // sizeof works on structs: it can be bigger than the sum of the fields (padding).
    printf("a Hero is %zu bytes, a tile is %zu bytes\n", sizeof(Hero), sizeof(OPXTile));

    return 0;
}

// Your turn:
//   1. Add a "float speed" field to Hero and give each hero a different speed.
//   2. Write  static float hero_distance(Hero a, Hero b)  using vec2_len and vec2_sub.
//   3. Make an array of three Coin structs (x, y, value) and add up their values.
