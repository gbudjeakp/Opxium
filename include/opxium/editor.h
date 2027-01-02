#ifndef OPXIUM_EDITOR_H
#define OPXIUM_EDITOR_H

#include "types.h"
#include "camera.h"
#include "tilemap.h"

// Changing a level inside the running game: F2, in a game that is not packed (see debug.h). The game
// stands still meanwhile. Choose a symbol of the level's legend on the left and paint.
//
//   left button     paint; with Shift a whole rectangle
//   right button    take away
//   Alt + click     choose what is under the mouse
//   F               fill what is joined and the same
//   arrows or WASD  move about; the wheel zooms
//   Ctrl+Z, Ctrl+Y  undo, redo;  Ctrl+S saves (Cmd on a Mac)
//
// Closing it (F2 again) starts the level with what you changed, saved or not. A level with .file is saved
// there. One with its rows in C is saved as scenes/<name>.txt: put .file = "<name>.txt" in the level in place
// of .rows to use it. A scene with a tilemap in JSON can be painted with tiles too. Maps from Tiled and LDtk
// are changed in those programs; the game follows when you save there.

void opx_editor_open(OpxiumEngine* engine, bool open);
bool opx_editor_is_open(const OpxiumEngine* engine);
bool opx_editor_save(OpxiumEngine* engine);

// ── Used by the engine ────────────────────────────────────────────────────────

typedef struct { int x, y, stroke; char was, now; OPXTile tileWas, tileNow; } OPXEdit;

typedef struct {
    bool      open, changed, unsaved, symbols;   // symbols: a text level; otherwise tiles
    bool      keyF2, keyZ, keyY, keyS, keyF, mouseLeft, mouseRight, overUI;
    char      scene[64];
    OPXCamera camera, gameCamera;
    int       gameViews;
    char*     rows;          // w * h symbols
    int       w, h;
    char      symbol;        // what is painted
    OPXTile   tile;
    int       page;          // of tiles to choose from
    OPXTileCoord last, corner;
    bool      dragging;      // a rectangle
    OPXEdit*  edits;
    int       editCount, editCapacity, done, stroke;   // `done`: how many of them have not been undone
    char      told[160];
} OPXEditor;

void opx_editor_update(OpxiumEngine* engine);
void opx_editor_draw(OpxiumEngine* engine);    // over the world
void opx_editor_ui(OpxiumEngine* engine);
void opx_editor_free(OpxiumEngine* engine);

#endif // OPXIUM_EDITOR_H
