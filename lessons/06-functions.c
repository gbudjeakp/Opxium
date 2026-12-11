// Lesson 6: Functions
//
// A function is a named piece of code you can use again and again. You have been using
// them already: printf, sqrtf, vec2_add. Now you write your own.

#include <stdio.h>
#include <math.h>
#include "opxium/opxium.h"

// A prototype: promises that this function exists further down.
// That lets main call it before the compiler has seen its body.
int add_bonus(int score, int bonus);

// returnType name(parameters) { body }
// This one takes a number and gives back a number.
static float clamp_float(float value, float low, float high) {
    if (value < low) return low;
    if (value > high) return high;
    return value;
}

// Linear interpolation: 0 gives a, 1 gives b, 0.5 gives halfway.
static float lerp_float(float a, float b, float t) {
    return a + (b - a) * t;
}

// void means "gives nothing back". This one only prints.
static void print_hero(const char* name, int health) {
    printf("%s has %d health\n", name, health);
}

// Parameters are COPIES. Changing them does not change the caller's variable.
static void try_to_heal(int health) {
    health += 50;
    printf("inside the function health is %d\n", health);
}

// A function can call itself: recursion. 5! = 5 * 4 * 3 * 2 * 1
static int factorial(int n) {
    if (n <= 1) return 1;               // the stopping point: without it, it never ends
    return n * factorial(n - 1);
}

// A static variable inside a function remembers its value between calls.
static int next_id(void) {
    static int counter = 0;
    counter++;
    return counter;
}

int main(void) {
    printf("add_bonus(10, 5) = %d\n", add_bonus(10, 5));

    printf("clamp(150, 0, 100) = %.0f\n", clamp_float(150.0f, 0.0f, 100.0f));
    printf("clamp(-3, 0, 100)  = %.0f\n", clamp_float(-3.0f, 0.0f, 100.0f));
    printf("lerp(10, 20, 0.25) = %.1f\n", lerp_float(10.0f, 20.0f, 0.25f));

    print_hero("Pip", 90);

    int health = 40;
    try_to_heal(health);
    printf("outside the function health is still %d\n", health);

    printf("5! = %d\n", factorial(5));

    // (Call each one in its own statement: C does not promise which argument runs first.)
    int first = next_id();
    int second = next_id();
    int third = next_id();
    printf("ids: %d %d %d\n", first, second, third);

    // Engine functions work the same way: they take values and give one back.
    Vec2 hero = vec2(10.0f, 20.0f), coin = vec2(13.0f, 24.0f);
    float distance = vec2_len(vec2_sub(coin, hero));
    printf("distance to the coin: %.1f\n", distance);

    return 0;
}

// The body of the function promised above:
int add_bonus(int score, int bonus) {
    return score + bonus;
}

// Your turn:
//   1. Write a function  int max_of(int a, int b)  that returns the larger one.
//   2. Write  float to_pixels(float tiles, float tileSize)  and use it.
//   3. Write a function that takes a hero's health and returns true if it is below 25.
//      (You need #include <stdbool.h> for bool.)
