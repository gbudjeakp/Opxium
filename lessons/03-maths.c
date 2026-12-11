// Lesson 3: Numbers and maths
//
// Games are mostly arithmetic: positions, speeds, distances, timers.

#include <stdio.h>
#include <math.h>
#include "opxium/opxium.h"   // for Vec2 and its helpers

int main(void) {
    // The usual operators: + - * /   and % (the remainder after dividing)
    printf("7 + 2 = %d\n", 7 + 2);
    printf("7 * 2 = %d\n", 7 * 2);
    printf("7 / 2 = %d\n", 7 / 2);        // whole numbers divide to a whole number: 3, not 3.5!
    printf("7 %% 2 = %d\n", 7 % 2);       // the remainder: 1  (print a real % by writing %%)
    printf("7 / 2.0 = %.1f\n", 7 / 2.0);  // one decimal number makes the whole sum decimal

    // Order of operations works like school: * and / before + and -. Use brackets to be sure.
    printf("2 + 3 * 4 = %d, (2 + 3) * 4 = %d\n", 2 + 3 * 4, (2 + 3) * 4);

    // Changing between types is called casting.
    int tiles = 7;
    float half = (float)tiles / 2.0f;
    printf("half of %d tiles is %.1f\n", tiles, half);
    int whole = (int)3.99f;                   // casting to int chops off the decimals
    printf("(int)3.99 = %d\n", whole);

    // The maths library: #include <math.h>. The f versions work on floats.
    printf("sqrt(25)     = %.1f\n", sqrtf(25.0f));
    printf("|-4.5|       = %.1f\n", fabsf(-4.5f));
    printf("floor(2.7)   = %.1f\n", floorf(2.7f));
    printf("2 to the 10  = %.0f\n", powf(2.0f, 10.0f));

    // Using time: distance = speed * time. dt is "delta time", the time of one frame.
    float speed = 240.0f;                     // pixels per second
    float dt    = 1.0f / 60.0f;               // one frame at 60 frames per second
    float x     = 100.0f;
    for (int frame = 0; frame < 60; frame++) x += speed * dt;   // one second of frames
    printf("after one second the hero moved from 100 to %.1f\n", x);

    // Opxium's Vec2 holds an x and a y together, with helper functions.
    Vec2 a = vec2(3.0f, 4.0f);
    Vec2 b = vec2(1.0f, 2.0f);
    Vec2 sum = vec2_add(a, b);
    printf("a + b = (%.1f, %.1f)\n", sum.x, sum.y);
    printf("length of a = %.1f\n", vec2_len(a));          // Pythagoras: sqrt(3*3 + 4*4)
    Vec2 dir = vec2_norm(a);                              // same direction, length 1
    printf("a pointing direction = (%.2f, %.2f)\n", dir.x, dir.y);

    // Computers store decimals approximately. Never compare floats with ==.
    // (double is a float with about twice the precision; it is used here to show the problem.)
    double tenth = 0.1 + 0.2;
    printf("0.1 + 0.2 is exactly 0.3? %s\n", tenth == 0.3 ? "yes" : "no");
    printf("close enough to 0.3? %s\n", fabs(tenth - 0.3) < 0.0001 ? "yes" : "no");

    return 0;
}

// Your turn:
//   1. How many whole minutes are in 725 seconds? Use / and % to print "12 min 5 s".
//   2. Make a Vec2 called hero at (10, 20) and a Vec2 called coin at (13, 24).
//      Print the distance between them with vec2_sub and vec2_len.
