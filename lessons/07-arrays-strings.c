// Lesson 7: Arrays and strings
//
// An array is a row of boxes of the same type, numbered from ZERO.

#include <stdio.h>
#include <string.h>

#define MAP_W 8
#define MAP_H 4

int main(void) {
    // An array of five ints. The first is scores[0], the last scores[4].
    int scores[5] = {120, 80, 250, 40, 175};
    printf("first = %d, last = %d\n", scores[0], scores[4]);

    scores[1] = 95;                         // change one element

    // The usual way to visit every element, and the usual way to find the length:
    int count = (int)(sizeof(scores) / sizeof(scores[0]));
    int total = 0;
    for (int i = 0; i < count; i++) {
        total += scores[i];
    }
    printf("%d scores, total %d, average %.1f\n", count, total, (float)total / count);

    // Find the biggest:
    int best = scores[0];
    for (int i = 1; i < count; i++) {
        if (scores[i] > best) best = scores[i];
    }
    printf("best score: %d\n", best);

    // DANGER: scores[5] does not exist. C will not stop you reading or writing it,
    // and the result is a crash or silent corruption. Always keep i < count.

    // A 2D array is a grid, just like a tilemap: [row][column].
    char map[MAP_H][MAP_W + 1] = {
        "########",
        "#..o...#",
        "#.##.#.#",
        "########",
    };
    int coins = 0;
    for (int y = 0; y < MAP_H; y++) {
        for (int x = 0; x < MAP_W; x++) {
            if (map[y][x] == 'o') coins++;
        }
        printf("%s\n", map[y]);
    }
    printf("coins on the map: %d\n", coins);

    // Strings are arrays of char that end with a hidden zero (the "null terminator").
    char name[16] = "Pip";
    printf("name = %s, length = %zu\n", name, strlen(name));

    // Never compare strings with ==. Use strcmp: it returns 0 when they are equal.
    if (strcmp(name, "Pip") == 0) printf("hello again, Pip\n");

    // Build text safely with snprintf: it never writes past the end of the array.
    char label[32];
    snprintf(label, sizeof(label), "%s has %d coins", name, coins);
    printf("%s\n", label);

    // This is how the action names in controls.json are stored: arrays of char.
    char action[32] = "jump";
    printf("action \"%s\" is %zu letters\n", action, strlen(action));

    return 0;
}

// Your turn:
//   1. Add a sixth score and make sure the average and best still come out right.
//   2. Count how many walls ('#') the map has.
//   3. Change the map so the coin is somewhere else, and check the count.
