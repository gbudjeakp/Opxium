#ifndef OPXIUM_DEBUG_H
#define OPXIUM_DEBUG_H

#include "types.h"
#include "math.h"
#include <stddef.h>

// A look inside the running game. F3 opens it: how long each part of a frame takes, what is drawn, what
// blocks and what the physics bodies are, over the game; stop, one frame at a time, slow motion; and
// sliders for the numbers you name here. It is not in a game packed with `opxium share`, and
// "debugView": false in config/game.json leaves the key to the game.
//
//   opx_tune(engine, "storm/armour", &armour, 0, 1);              // once, when the game starts
//   opx_debug_text(engine, foe.head, "%s %.0f", foe.state, foe.fear);   // every frame, from draw or update
//   opx_debug_box(engine, foe.hitBox, 0xFF4040);

// A slider for one of your numbers. The part before the / is its heading. The number has to stay where it
// is (static, or in your game). The same name again takes the new place. At most 64.
void opx_tune(OpxiumEngine* engine, const char* name, float* value, float min, float max);

// Only seen while the view is open, and cost nothing otherwise. Places are in world units.
bool opx_debug_is_open(const OpxiumEngine* engine);
void opx_debug_open(OpxiumEngine* engine, bool open);
void opx_debug_box(OpxiumEngine* engine, OPXRect world, uint32_t color);
void opx_debug_line(OpxiumEngine* engine, Vec2 from, Vec2 to, uint32_t color);
void opx_debug_circle(OpxiumEngine* engine, Vec2 at, float radius, uint32_t color);
void opx_debug_path(OpxiumEngine* engine, const Vec2* points, int count, uint32_t color);
void opx_debug_text(OpxiumEngine* engine, Vec3 at, const char* format, ...);

// For the list of entities (a button in the panel, or `entities` in the console): what a component is called,
// and, if you like, a function that writes what is in it.
typedef void (*OPXShowFn)(const void* component, char* out, size_t size);
void opx_debug_component(OpxiumEngine* engine, uint8_t component, const char* name, OPXShowFn show);

// ── Used by the engine ────────────────────────────────────────────────────────

#define OPX_MAX_TUNES       64
#define OPX_DEBUG_FRAMES    90
#define OPX_DEBUG_MOST      1024   // shapes and words a frame

typedef struct {
    bool  open, keyWasDown;
    bool  hideTiles, hideBodies;
    bool  stopped, step;
    float speed;                          // 1 is the game's own
    float frames[OPX_DEBUG_FRAMES];       // milliseconds of work, newest at `next`
    int   next;
    struct { char name[48]; float* value; float min, max, start; } tunes[OPX_MAX_TUNES];
    int   tuneCount;
    struct { Vec2 a, b; uint32_t color; } *lines;
    struct { Vec3 at; char text[64]; } *words;
    int   lineCount, wordCount;
    bool  entities;                       // the list is shown
    uint32_t chosen;                      // 1 + an entity of it
    struct { char name[24]; OPXShowFn show; } components[64];
} OPXDebug;

void  opx_debug_update(OpxiumEngine* engine);          // the key
float opx_debug_time(OpxiumEngine* engine, float dt);  // what is left of the game's time
void  opx_debug_draw(OpxiumEngine* engine);            // over the world
void  opx_debug_words(OpxiumEngine* engine);           // the texts, before the UI
void  opx_debug_ui(OpxiumEngine* engine);              // the panel
void  opx_debug_free(OpxiumEngine* engine);

#endif // OPXIUM_DEBUG_H
