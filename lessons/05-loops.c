// Lesson 5: Loops
//
// A loop repeats code. A game is itself one giant loop: update, draw, repeat.

#include <stdio.h>
#include "opxium/opxium.h"

int main(void) {
    // for (start; keep going while this is true; after each time do this)
    for (int i = 1; i <= 5; i++) {
        printf("%d ", i);
    }
    printf("\n");

    // Counting down, and in steps of two:
    for (int i = 10; i > 0; i -= 3) printf("%d ", i);
    printf("\n");

    // while: repeat as long as a condition holds
    int coins = 0;
    while (coins < 3) {
        coins++;
        printf("collected coin %d\n", coins);
    }

    // do-while: always runs at least once, then checks
    int tries = 0;
    do {
        tries++;
    } while (tries < 4);
    printf("tried %d times\n", tries);

    // break leaves the loop early, continue skips to the next round
    for (int i = 1; i <= 10; i++) {
        if (i % 2 == 0) continue;          // skip even numbers
        if (i > 7) break;                  // stop after 7
        printf("odd: %d\n", i);
    }

    // Loops inside loops: rows and columns
    for (int row = 0; row < 3; row++) {
        for (int col = 0; col < 6; col++) {
            printf("%c", (row + col) % 2 == 0 ? '#' : '.');
        }
        printf("\n");
    }

    // A real game idea: simulate a jump frame by frame.
    // Gravity pulls the speed down a little each step; the speed moves the height.
    float height = 0.0f, velocity = 6.0f;
    float gravity = -12.0f, dt = 1.0f / 10.0f;
    int steps = 0;
    do {
        velocity += gravity * dt;
        height   += velocity * dt;
        steps++;
        // Below the ground the hero has landed: show 0 (and avoid printing a tiny -0.00)
        printf("step %2d: height %5.2f\n", steps, height > 0.0f ? height : 0.0f);
    } while (height > 0.0f);
    printf("the jump took %d steps (%.1f seconds)\n", steps, steps * dt);

    // The engine's fixed timestep: how many 1/60 s steps fit in a slow 50 ms frame?
    float leftover = 0.0f;
    int n = opxium_fixed_steps(&leftover, 0.05f, 1.0f / 60.0f, 5);
    printf("a 50 ms frame runs %d fixed steps\n", n);

    return 0;
}

// Your turn:
//   1. Print the 7 times table (7, 14, ... 70) with a for loop.
//   2. Change the grid to 5 rows by 10 columns.
//   3. Make the jump higher by changing velocity. How does the step count change?
//   4. Danger: delete "height += ..." in the jump loop and run it. It never ends.
//      Stop a stuck program with Ctrl+C in the terminal.
