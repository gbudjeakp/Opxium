// Lesson 11: Enums, constants and bit flags
//
// Small whole numbers can carry a lot of meaning. This lesson shows the tricks the engine
// uses for tile types and tile properties.

#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include "opxium/opxium.h"

// Enum values count up from zero unless you say otherwise.
typedef enum {
    TERRAIN_WATER,          // 0
    TERRAIN_SAND,           // 1
    TERRAIN_GRASS,          // 2
    TERRAIN_ROCK = 10,      // 10
    TERRAIN_SNOW            // 11 (counts on from the last one)
} Terrain;

// A table indexed by an enum is a handy way to get a name:
static const char* terrain_name(Terrain t) {
    switch (t) {
        case TERRAIN_WATER: return "water";
        case TERRAIN_SAND:  return "sand";
        case TERRAIN_GRASS: return "grass";
        case TERRAIN_ROCK:  return "rock";
        case TERRAIN_SNOW:  return "snow";
    }
    return "unknown";
}

// Print a byte as eight binary digits so we can SEE the bits.
static void print_bits(uint8_t value) {
    for (int bit = 7; bit >= 0; bit--) printf("%d", (value >> bit) & 1);
}

int main(void) {
    printf("sand is %d, rock is %d, snow is %d\n", TERRAIN_SAND, TERRAIN_ROCK, TERRAIN_SNOW);
    printf("terrain 10 is %s\n", terrain_name(TERRAIN_ROCK));

    // A byte has eight on/off switches (bits). Each flag takes one switch:
    //   OPX_TILE_BLOCKED = 0x01  =  00000001
    //   OPX_TILE_ONEWAY  = 0x02  =  00000010
    //   OPX_TILE_HAZARD  = 0x04  =  00000100
    printf("blocked=%d oneway=%d hazard=%d\n", OPX_TILE_BLOCKED, OPX_TILE_ONEWAY, OPX_TILE_HAZARD);

    uint8_t flags = 0;
    printf("start:        "); print_bits(flags); printf("\n");

    flags |= OPX_TILE_BLOCKED;              // |=  turns a flag ON
    flags |= OPX_TILE_HAZARD;
    printf("blocked+hazard: "); print_bits(flags); printf("\n");

    bool isHazard = (flags & OPX_TILE_HAZARD) != 0;     // &   tests whether a flag is on
    bool isOneWay = (flags & OPX_TILE_ONEWAY) != 0;
    printf("hazard? %s   one-way? %s\n", isHazard ? "yes" : "no", isOneWay ? "yes" : "no");

    flags &= ~OPX_TILE_BLOCKED;             // &= ~ turns a flag OFF
    printf("after clearing blocked: "); print_bits(flags); printf("\n");

    flags ^= OPX_TILE_ONEWAY;               // ^=  flips a flag
    printf("after flipping one-way: "); print_bits(flags); printf("\n");

    // Shifts move bits: 1 << 3 is 00001000, which is 8.
    printf("1 << 3 = %d, 40 >> 2 = %d\n", 1 << 3, 40 >> 2);

    // The engine does exactly this: one byte per tile holds all its properties.
    OPXTilemap map;
    if (opx_tilemap_create(&map, 3, 1, 16.0f)) {
        opx_tilemap_at(&map, 0, 0)->flags = OPX_TILE_BLOCKED;
        opx_tilemap_at(&map, 1, 0)->flags = OPX_TILE_HAZARD;
        opx_tilemap_at(&map, 2, 0)->flags = OPX_TILE_ONEWAY | OPX_TILE_HAZARD;
        for (int x = 0; x < 3; x++) {
            uint8_t f = opx_tilemap_at(&map, x, 0)->flags;
            printf("tile %d: blocked=%d oneway=%d hazard=%d\n", x,
                   (f & OPX_TILE_BLOCKED) != 0, (f & OPX_TILE_ONEWAY) != 0, (f & OPX_TILE_HAZARD) != 0);
        }
        opx_tilemap_destroy(&map);
    }

    return 0;
}

// Your turn:
//   1. Add TERRAIN_LAVA to the enum. The compiler will warn about the switch. Fix it.
//   2. Define your own flag, #define MY_ICE 0x08, and set it on a tile.
//   3. Why must each flag be a different power of two (1, 2, 4, 8, 16...)?
