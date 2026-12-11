// Lesson 1: Hello, Opxium
//
// Run it:   make lesson N=1
//
// Every C program is a list of instructions the computer follows from top to bottom,
// starting at a function called main. Lines starting with // are comments: notes for
// humans that the computer ignores.

#include <stdio.h>          // gives us printf, which prints text
#include "opxium/opxium.h"  // gives us the engine's names, such as OPXIUM_VERSION_MAJOR

int main(void) {
    printf("Hello, world!\n");

    // \n means "start a new line". Without it the next text continues on the same line.
    printf("Opxium engine version %d.%d.%d\n",
           OPXIUM_VERSION_MAJOR, OPXIUM_VERSION_MINOR, OPXIUM_VERSION_PATCH);

    // %d is a hole in the text that gets filled with a whole number.
    // Other special characters: \t is a tab, \" is a quote mark, \\ is a backslash.
    printf("Tab:\t[ ]\nQuote: \"hi\"\nBackslash: \\\n");

    return 0;           // 0 means "everything went fine"
}

// Your turn:
//   1. Change "Hello, world!" to your own name and run it again.
//   2. Add a third printf that prints your favourite number with %d.
//   3. Delete one of the semicolons and run it. Read the error message: it names the
//      line. Put the semicolon back.
