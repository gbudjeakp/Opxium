#include "opxium/opxium.h"
#include "scripts/game.h"
#include "ui/hud.h"

// Hand the engine our functions; it calls them for us from now on. The window title and size come
// from config/game.json.
int main(void) {
    static Game game;   // everything the game remembers; starts out all zero
    return opx_game_run(&(OPXGame){
        .data        = &game,               // handed to every function below
        .start       = game_start,          // once: load things
        .update      = game_update,         // every frame: read the keyboard
        .fixedUpdate = game_fixed_update,   // 60 times a second: move
        .draw        = game_draw,           // every frame: queue pictures
        .ui          = hud_draw,            // every frame: the score
    });
}
