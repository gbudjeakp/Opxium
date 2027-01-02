#ifndef OPXIUM_CONSOLE_H
#define OPXIUM_CONSOLE_H

#include "types.h"
#include "input.h"

// A line to type commands into while the game runs: F4, in a game that is not packed (see debug.h).
// `help` lists what there is: level, levels, set, speed, memory, entities, quit, and your own:
//
//   static void give(OpxiumEngine* engine, int count, const char** words, void* game) {
//       if (count < 2) { opx_console_print(engine, "give <item> [how many]"); return; }
//       opx_bag_add(&((Game*)game)->bag, words[1], count > 2 ? atoi(words[2]) : 1);
//   }
//   opx_command(engine, "give", "<item> [how many]", give, game);

typedef void (*OPXCommandFn)(OpxiumEngine* engine, int count, const char** words, void* data);   // words[0] is its name

// The texts are not copied. The same name again replaces it, also one of the engine's. At most 64.
bool opx_command(OpxiumEngine* engine, const char* name, const char* help, OPXCommandFn fn, void* data);
// As if it was typed; false if there is no such command. "Quotes" keep words together.
bool opx_command_run(OpxiumEngine* engine, const char* line);
void opx_console_print(OpxiumEngine* engine, const char* format, ...);
void opx_console_open(OpxiumEngine* engine, bool open);

// ── Used by the engine ────────────────────────────────────────────────────────

#define OPX_MAX_COMMANDS  64
#define OPX_CONSOLE_LINES 64

typedef struct {
    bool open, f4, up, down;
    struct { const char* name; const char* help; OPXCommandFn fn; void* data; } commands[OPX_MAX_COMMANDS];
    int  commandCount;
    char lines[OPX_CONSOLE_LINES][160];
    int  lineCount;                          // all that were printed; the last ones are kept
    char typed[16][OPX_TEXT_FIELD_MAX];      // before
    int  typedCount, looking;
    OPXTextField field;
} OPXConsole;

void opx_console_update(OpxiumEngine* engine);
void opx_console_ui(OpxiumEngine* engine);

#endif // OPXIUM_CONSOLE_H
