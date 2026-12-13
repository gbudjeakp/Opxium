#include "opxium/opxium.h"
#include "scripts/game.h"
#include "ui/hud.h"

// The engine calls these functions when their time comes. Window title and size are in
// config/game.json.
int main(void) {
    return opx_game_run(&(OPXGame){
        .update = game_update,   // every frame: scripts/game.c
        .ui     = hud_draw,      // every frame: ui/hud.c
    });
}
