#ifndef OPXIUM_TURNS_H
#define OPXIUM_TURNS_H

#include "tilemap.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Turn-based play: whose turn it is, where they can go, and taking a move back. To wait for an
// animation before the next turn, put the turn's steps in a cutscene (cutscene.h).

// ── Whose turn ────────────────────────────────────────────────────────────────
// In rounds: everyone once, the highest score first, asked again each round.
//
//   static float by_speed(int who, void* game) { return units[who].speed; }
//   opx_turns_begin(&turns, by_speed, game);
//   for (int i = 0; i < unitCount; i++) opx_turns_add(&turns, i);
//   int who = opx_turns_next(&turns);                  // and again when that one is done
//
// With `timeline` set there are no rounds: someone twice as fast simply comes twice as often, and
// opx_turns_delay makes a heavy attack cost more time than a light one.

#define OPX_MAX_TURNS 128

typedef float (*OPXTurnFn)(int who, void* data);

typedef struct {
    OPXTurnFn score;       // higher is earlier; on a timeline it is the speed
    void*     data;
    bool      timeline;
    int       round;       // from 1
    int       current;     // whose turn it is; -1 before the first
    struct { int who; double due; bool had; } list[OPX_MAX_TURNS];
    int       count;
    double    now;
} OPXTurns;

void opx_turns_begin(OPXTurns* turns, OPXTurnFn score, void* data);
bool opx_turns_add(OPXTurns* turns, int who);      // also in the middle of a round: they still come in it
void opx_turns_remove(OPXTurns* turns, int who);   // fallen; their turn does not come
int  opx_turns_next(OPXTurns* turns);              // ends the turn there is; -1 if nobody is left
// Who comes next, for a strip of faces, without changing anything. Returns how many it wrote.
int  opx_turns_upcoming(const OPXTurns* turns, int* out, int most);
// Comes this much later: 1 is one whole turn of someone with speed 1. Only on a timeline.
void opx_turns_delay(OPXTurns* turns, int who, float amount);

// ── Where someone can go ──────────────────────────────────────────────────────
// What it costs to step onto a tile; less than 0 is not at all. NULL: 1, and not through
// OPX_TILE_BLOCKED or up or down more than one level.
typedef float (*OPXStepCostFn)(const OPXTilemap* map, OPXTileCoord from, OPXTileCoord to, void* data);

typedef struct {
    int    width, height;
    float* cost;          // for each tile, row by row: what it takes to get there; less than 0 out of reach
    int*   from;          // the tile before it, -1 at the start
} OPXReach;

// Every tile within `budget` of `start`, in four directions, or eight (1.41 for a diagonal)
bool  opx_reach(OPXReach* reach, const OPXTilemap* map, OPXTileCoord start, float budget, bool diagonal,
                OPXStepCostFn cost, void* data);
void  opx_reach_free(OPXReach* reach);
float opx_reach_cost(const OPXReach* reach, OPXTileCoord to);    // less than 0: out of reach
// The way there, both ends included. Returns how many tiles, 0 out of reach, -1 if `most` is too few.
int   opx_reach_path(const OPXReach* reach, OPXTileCoord to, OPXTileCoord* out, int most);

// ── Taking it back ────────────────────────────────────────────────────────────
// Keeps copies of a piece of the game: one struct without pointers, holding all a move can change.
//
//   opx_undo_push(&undo, &board, sizeof(board));       // before the move
//   opx_undo_back(&undo, &board, sizeof(board));       // takes it back; opx_undo_again does it over

typedef struct {
    struct OPXUndoStep_* steps;
    int                  count, at, capacity;
    int                  most;     // how many to keep; 0 is 100
} OPXUndo;

bool opx_undo_push(OPXUndo* undo, const void* data, size_t size);
bool opx_undo_back(OPXUndo* undo, void* data, size_t size);    // false if there is nothing to take back
bool opx_undo_again(OPXUndo* undo, void* data, size_t size);
void opx_undo_clear(OPXUndo* undo);                            // when it may no longer be undone; also frees

#endif // OPXIUM_TURNS_H
