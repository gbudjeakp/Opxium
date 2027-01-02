#ifndef OPXIUM_BAG_UI_H
#define OPXIUM_BAG_UI_H

#include "items.h"
#include "widgets.h"

// Bags on the screen (see items.h): cells that things are dragged between with the mouse, or picked up and
// put down with the keys or a gamepad. Whether a thing may go somewhere is asked of the bag's rule, and
// the cells where the one in hand may not go turn red.
//
//   static OPXBagView view = {.picture = item_picture};          // kept between frames; one for all the bags
//   OPX_UI_ROW() {                                               // that things can go between
//       opx_ui_bag(&view, "pack", &game->pack, 6);
//       opx_ui_bag(&view, "chest", &game->chest, 4);
//   }
//   if (opx_ui_bag_hand(&view)) ...                              // after them all: dropped on no bag

typedef struct {
    // The picture of a thing; without this, or with texture 0 and no size, its name is written
    OPXUIPicture (*picture)(void* game, const OPXItem* item);
    // Words for the box beside the mouse, more than the name; may be NULL
    void (*about)(void* game, const OPXItem* item, char* out, size_t size);
    void* game;
    float cell;           // pixels across; 0 = 44
    int   part;           // how many go along when something is taken: 0 all, -1 half. Set it from a key

    // What is in the hand; from == NULL for nothing. It stays in its bag until it is put down.
    OPXBag* from;
    int     slot, count;
    bool    dragged;      // with the mouse
    Vec2    at;           // where the mouse took it
    bool    landed;
    OPXBag* lastFrom;     // what opx_ui_bag_hand was true for
    int     lastSlot;
} OPXBagView;

// Gives the slot that was clicked, or chosen twice with the keys, to use or wear what is in it; -1 for none.
// `columns` only for a bag without a grid; a grid knows its width.
int  opx_ui_bag(OPXBagView* view, const char* id, OPXBag* bag, int columns);
// Draws what is in the hand. True when it was let go outside every bag and panel: view->lastFrom,
// lastSlot and count say what. Throw it away with opx_bag_take_slot, or do nothing and it stays.
bool opx_ui_bag_hand(OPXBagView* view);

#endif // OPXIUM_BAG_UI_H
