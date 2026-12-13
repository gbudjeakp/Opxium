#ifndef OPXIUM_RUN_H
#define OPXIUM_RUN_H

#include "engine.h"

// The functions that make up a game. The engine calls each one when its time comes. Leave out the
// ones you do not need.
//
//     int main(void) {
//         static Game game;
//         return opx_game_run(&(OPXGame){
//             .data   = &game,
//             .start  = game_start,
//             .update = game_update,
//             .draw   = game_draw,
//         });
//     }
typedef struct {
    void*          data;          // yours: handed to every function below as `userData`
    bool         (*start)(OpxiumEngine* engine, void* userData);   // once, before the first frame; false stops
    OpxiumUpdateFn update;        // every frame
    OpxiumUpdateFn fixedUpdate;   // at a constant step, for movement
    OpxiumDrawFn   draw;          // every frame: queue sprites
    OpxiumUIFn     ui;            // every frame: the menu and the score
    void         (*stop)(OpxiumEngine* engine, void* userData);    // once, at the end
} OPXGame;

// Opens the window, runs the game until it is closed and cleans up. Returns what main should.
// For more control, do it yourself with opxium_engine_init, _run and _shutdown.
int opx_game_run(const OPXGame* game);

#endif // OPXIUM_RUN_H
