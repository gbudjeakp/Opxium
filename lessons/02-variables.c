// Lesson 2: Variables and types
//
// A variable is a named box that holds a value. C needs to know what KIND of value
// goes in each box, so every variable has a type.

#include <stdio.h>
#include <stdbool.h>        // gives us bool, true and false

#define MAX_HEALTH 100      // a name for a number that never changes

int main(void) {
    int   health = 80;      // int: a whole number (can be negative)
    float speed  = 2.5f;    // float: a number with a decimal point (the f marks it as a float)
    char  grade  = 'A';     // char: one character, in single quotes
    bool  alive  = true;    // bool: true or false
    const int lives = 3;    // const: this one can never be changed after it is set

    printf("health = %d of %d\n", health, MAX_HEALTH);
    printf("speed  = %f\n", speed);          // %f prints a float with six decimals
    printf("speed  = %.1f\n", speed);        // %.1f prints one decimal
    printf("grade  = %c\n", grade);          // %c prints one character
    printf("alive  = %d\n", alive);          // a bool prints as 1 (true) or 0 (false)
    printf("lives  = %d\n", lives);

    // A variable can change. "=" does not mean "equals", it means "store this value".
    health = health - 30;
    printf("after a hit: %d\n", health);

    // Shorthand: these three lines do the same thing.
    health = health + 5;
    health += 5;
    health++;                // ++ adds one
    printf("after healing: %d\n", health);

    // How much memory does each type take? sizeof tells us, in bytes.
    printf("an int takes %zu bytes, a float %zu, a char %zu, a double %zu\n",
           sizeof(int), sizeof(float), sizeof(char), sizeof(double));

    // Text: a string is a list of chars in double quotes, printed with %s.
    printf("The hero's name is %s\n", "Pip");

    // A variable you have not set holds garbage. Always give it a value:
    int score = 0;
    printf("score starts at %d\n", score);

    return 0;
}

// Your turn:
//   1. Make a variable called coins (an int) and print it.
//   2. Make a float called gravity set to 9.81f and print it with two decimals.
//   3. Try changing "lives" after it is set. What does the compiler say?
