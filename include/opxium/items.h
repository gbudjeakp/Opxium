#ifndef OPXIUM_ITEMS_H
#define OPXIUM_ITEMS_H

#include "random.h"
#include "save.h"

// Things, and places to keep them: bags, equipment slots, a shop's shelves, a chest. What a thing
// does, and who may carry or wear it, is asked of the game.
//
// assets/items.json (any fields you add are kept for you to read):
//   {"sword":  {"name": "Iron sword", "price": 40, "weight": 3, "kind": "weapon", "damage": 6},
//    "potion": {"name": "Potion", "stack": 10, "price": 5}}
//
//   OPXItems items = {0};
//   opx_items_load(&items, &engine->project, "items.json");
//   OPXBag bag = opx_bag_make(&items, 20);
//   opx_bag_add(&bag, "potion", 12);                   // two stacks; gives how many did not fit
//   if (opx_bag_count(&bag, "potion") > 0) opx_bag_take(&bag, "potion", 1);
//   opx_item_number(opx_items_find(&items, "sword"), "damage", 1);      // 6

#define OPX_ITEM_ID    32
#define OPX_ITEM_VALUES 4

// ── Kinds of things ───────────────────────────────────────────────────────────

typedef struct {
    char        id[OPX_ITEM_ID];
    char        name[64];
    int         stack;          // how many in one slot; 0 or 1: one
    int         w, h;           // cells it covers in a bag with a grid; 0 is 1
    double      price, weight;
    const void* data;           // anything of yours, for kinds written in C
    const void* json;           // its fields, for opx_item_number and opx_item_string
} OPXItemDef;

typedef struct {
    OPXItemDef* defs;
    int         count, capacity;
    void*       files[8];       // the JSON that was read
    int         fileCount;
} OPXItems;

bool opx_items_add(OPXItems* items, const OPXItemDef* def);       // the same id again replaces it
bool opx_items_parse(OPXItems* items, const char* json);          // adds to what there is
bool opx_items_load(OPXItems* items, const OPXProject* project, const char* file);   // assets/<file>
void opx_items_free(OPXItems* items);
// Good until the next kind is added; NULL if there is no such thing
const OPXItemDef* opx_items_find(const OPXItems* items, const char* id);
double      opx_item_number(const OPXItemDef* def, const char* field, double fallback);
const char* opx_item_string(const OPXItemDef* def, const char* field, const char* fallback);

// ── Bags ──────────────────────────────────────────────────────────────────────

// What is in a slot. Two are only stacked if their values and label are the same too.
typedef struct {
    char   id[OPX_ITEM_ID];          // "" for an empty slot
    int    count;
    double values[OPX_ITEM_VALUES];  // yours: wear, level...
    char   label[32];                // yours: a name the player gave it
} OPXItem;

struct OPXBag;
// Whether `item` may be in this slot; item->count is how many there would be. For class, clan, the
// kind of slot, a weight that is too much (opx_bag_weight is without it).
typedef bool (*OPXBagRule)(void* game, const struct OPXBag* bag, int slot, const OPXItem* item);
typedef void (*OPXBagChanged)(void* game, struct OPXBag* bag, int slot);   // after every change of a slot

typedef struct OPXBag {
    const OPXItems* items;
    OPXItem*        slots;
    int             slotCount;
    int             gridW;       // a grid this wide: things cover w x h cells, and are in the slot of their top left
    OPXBagRule      rule;
    OPXBagChanged   changed;
    void*           game;        // given to both
} OPXBag;

OPXBag opx_bag_make(const OPXItems* items, int slots);
OPXBag opx_bag_make_grid(const OPXItems* items, int w, int h);
void   opx_bag_free(OPXBag* bag);

int    opx_bag_add(OPXBag* bag, const char* id, int count);      // on stacks first, then in empty slots. Gives how many did not fit.
int    opx_bag_put(OPXBag* bag, const OPXItem* item);            // the same, with its values and label
bool   opx_bag_set(OPXBag* bag, int slot, const OPXItem* item);  // in one slot; NULL empties it. False if it may not be there.
int    opx_bag_take(OPXBag* bag, const char* id, int count);     // gives how many there were to take
OPXItem opx_bag_take_slot(OPXBag* bag, int slot, int count);     // what was taken; count 0 in it for nothing
int    opx_bag_count(const OPXBag* bag, const char* id);
double opx_bag_weight(const OPXBag* bag);

// Moves `count` (0: all) to another slot, of the same bag or another: into an empty one, onto a stack
// of the same (as many as fit), or for all of it swapped with what is there. False, and nothing has
// changed, if a rule or the room says no. Splitting a stack is moving a part of it.
bool   opx_bag_move(OPXBag* from, int fromSlot, OPXBag* to, int toSlot, int count);
// Whether it could be in this slot if `ignore` (a slot, or -1) were empty
bool   opx_bag_fits(const OPXBag* bag, int slot, const OPXItem* item, int ignore);
// Which slot a cell of a grid belongs to, -1 if nothing covers it. Without a grid, the slot itself.
int    opx_bag_slot_at(const OPXBag* bag, int cell);
// Joins stacks and puts things in order: by `compare` (as for qsort, of OPXItem), or by the order
// of the kinds. False, and nothing has changed, if they would not fit that way.
bool   opx_bag_sort(OPXBag* bag, int (*compare)(const void*, const void*));

// Under a prefix, such as "bag.". Loading replaces what is in it; things that are no longer a kind
// are left out.
void   opx_bag_save(const OPXBag* bag, OPXSave* save, const char* prefix);
void   opx_bag_load(OPXBag* bag, const OPXSave* save, const char* prefix);

// ── Loot ──────────────────────────────────────────────────────────────────────
//
//   static const OPXLoot WOLF[] = {
//       {.id = "pelt", .always = true},
//       {.id = "fang", .weight = 30, .min = 1, .max = 2},
//       {.id = "ring", .weight = 1},
//       {.id = NULL,   .weight = 69},                // nothing
//   };
//   OPXItem got[4];
//   int n = opx_loot_roll(&rng, WOLF, 4, 1, false, got, 4);

typedef struct {
    const char* id;          // NULL: nothing
    float       weight;
    int         min, max;    // how many; 0 and 0 is one
    bool        always;      // a sure drop, besides the rolls
} OPXLoot;

// Every sure drop, and `rolls` draws by weight; with `noDoubles` nothing is drawn twice. Gives how
// many were written to `out`. The same seed gives the same loot. rng NULL is the shared one.
int opx_loot_roll(OPXRandom* rng, const OPXLoot* table, int entries, int rolls, bool noDoubles, OPXItem* out, int most);

#endif // OPXIUM_ITEMS_H
