// Unit tests for kinds of things, bags and loot
#include "opxium/opxium.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static bool same(double a, double b) { return fabs(a - b) < 0.001; }


static const char* JSON =
    "{\"sword\":{\"name\":\"Iron sword\",\"price\":40,\"weight\":3,\"kind\":\"weapon\",\"damage\":6,\"w\":1,\"h\":3},"
    "\"potion\":{\"name\":\"Potion\",\"stack\":10,\"weight\":0.5},"
    "\"shield\":{\"w\":2,\"h\":2,\"weight\":5},\"bad\":3}";

static int changes;
static void changed(void* game, OPXBag* bag, int slot) { (void)game; (void)bag; (void)slot; changes++; }
static bool light(void* game, const OPXBag* bag, int slot, const OPXItem* item) {
    (void)slot;
    const OPXItemDef* def = opx_items_find(bag->items, item->id);
    // The stack it joins is in the weight already
    const double there = bag->slots[slot].count > 0 ? def->weight * bag->slots[slot].count : 0;
    return opx_bag_weight(bag) - there + def->weight * item->count <= *(const double*)game;
}
static bool weapons(void* game, const OPXBag* bag, int slot, const OPXItem* item) {
    (void)game; (void)slot;
    return strcmp(opx_item_string(opx_items_find(bag->items, item->id), "kind", ""), "weapon") == 0;
}
static OPXItem thing(const char* id, int count) {
    OPXItem item = {.count = count};
    snprintf(item.id, sizeof(item.id), "%s", id);
    return item;
}

static void test_kinds(const OPXItems* items) {
    const OPXItemDef* sword = opx_items_find(items, "sword");
    CHECK(items->count == 3 && sword && strcmp(sword->name, "Iron sword") == 0 && sword->h == 3);
    CHECK(opx_item_number(sword, "damage", 1) == 6 && opx_item_number(sword, "speed", 2) == 2);
    CHECK(strcmp(opx_items_find(items, "shield")->name, "shield") == 0 && !opx_items_find(items, "bad"));
}

static void test_bag(const OPXItems* items) {
    OPXBag bag = opx_bag_make(items, 4);
    bag.changed = changed;
    CHECK(opx_bag_add(&bag, "potion", 12) == 0 && bag.slots[0].count == 10 && bag.slots[1].count == 2 && changes == 2);
    CHECK(opx_bag_add(&bag, "sword", 3) == 1 && opx_bag_count(&bag, "sword") == 2);
    CHECK(opx_bag_add(&bag, "nothing", 1) == 1);
    CHECK(opx_bag_take(&bag, "potion", 3) == 3 && bag.slots[1].count == 0 && bag.slots[0].count == 9);
    CHECK(opx_bag_take(&bag, "potion", 50) == 9 && opx_bag_count(&bag, "potion") == 0);

    opx_bag_add(&bag, "potion", 8);                                  // slot 0
    CHECK(opx_bag_move(&bag, 0, &bag, 1, 3) && bag.slots[0].count == 5 && bag.slots[1].count == 3);   // split
    CHECK(opx_bag_move(&bag, 1, &bag, 0, 0) && bag.slots[0].count == 8 && bag.slots[1].count == 0);   // stacked
    CHECK(!opx_bag_move(&bag, 0, &bag, 2, 1));                       // part of a stack cannot be swapped
    CHECK(opx_bag_move(&bag, 0, &bag, 2, 0) && strcmp(bag.slots[2].id, "potion") == 0 && strcmp(bag.slots[0].id, "sword") == 0);

    OPXItem named = thing("potion", 1);
    snprintf(named.label, sizeof(named.label), "Mine");
    CHECK(opx_bag_put(&bag, &named) == 0 && bag.slots[2].count == 8 && bag.slots[1].count == 1);   // does not stack
    CHECK(same(opx_bag_weight(&bag), 6 + 4.5));

    // A hand that only takes weapons: a swap needs both to be allowed
    OPXBag hand = opx_bag_make(items, 1);
    hand.rule = weapons;
    CHECK(!opx_bag_move(&bag, 2, &hand, 0, 0) && bag.slots[2].count == 8);
    CHECK(opx_bag_move(&bag, 0, &hand, 0, 0) && hand.slots[0].count == 1);
    CHECK(!opx_bag_move(&hand, 0, &bag, 2, 0) && hand.slots[0].count == 1 && bag.slots[2].count == 8);
    CHECK(opx_bag_move(&hand, 0, &bag, 0, 0) && hand.slots[0].count == 0);
    opx_bag_free(&hand);

    OPXSave* save = opx_save_new();
    bag.slots[3].values[1] = 0.25;
    opx_bag_save(&bag, save, "bag.");
    OPXBag back = opx_bag_make(items, 4);
    opx_bag_load(&back, save, "bag.");
    CHECK(memcmp(back.slots, bag.slots, sizeof(OPXItem) * 4) == 0);
    opx_save_free(save);
    opx_bag_free(&back);

    opx_bag_take_slot(&bag, 0, 1);
    CHECK(opx_bag_sort(&bag, NULL) && strcmp(bag.slots[0].id, "sword") == 0 && bag.slots[1].count == 8 && bag.slots[2].count == 1);
    opx_bag_free(&bag);

    double most = 2;
    OPXBag pouch = opx_bag_make(items, 3);
    pouch.rule = light;
    pouch.game = &most;
    CHECK(opx_bag_add(&pouch, "potion", 3) == 0 && opx_bag_add(&pouch, "potion", 3) == 2 && opx_bag_count(&pouch, "potion") == 4);
    opx_bag_free(&pouch);
}

static void test_grid(const OPXItems* items) {
    OPXBag bag = opx_bag_make_grid(items, 4, 3);
    CHECK(opx_bag_add(&bag, "sword", 1) == 0 && opx_bag_add(&bag, "shield", 1) == 0);
    CHECK(bag.slots[0].count == 1 && strcmp(bag.slots[1].id, "shield") == 0);
    CHECK(opx_bag_slot_at(&bag, 8) == 0 && opx_bag_slot_at(&bag, 6) == 1 && opx_bag_slot_at(&bag, 3) == -1);
    CHECK(opx_bag_add(&bag, "shield", 1) == 1);                       // no 2 x 2 hole left
    CHECK(opx_bag_move(&bag, 1, &bag, 2, 0) && opx_bag_slot_at(&bag, 1) == -1);   // over its own old place
    CHECK(!opx_bag_move(&bag, 2, &bag, 3, 0) && !opx_bag_move(&bag, 2, &bag, 10, 0) && opx_bag_slot_at(&bag, 7) == 2);
    OPXItem potion = thing("potion", 5);
    CHECK(!opx_bag_set(&bag, 7, &potion) && opx_bag_set(&bag, 9, &potion));
    CHECK(opx_bag_sort(&bag, NULL) && opx_bag_count(&bag, "shield") == 1 && opx_bag_count(&bag, "potion") == 5);
    opx_bag_free(&bag);
}

static void test_loot(void) {
    static const OPXLoot WOLF[] = {{.id = "pelt", .always = true}, {.id = "fang", .weight = 30, .min = 1, .max = 2},
                                   {.id = "ring", .weight = 10}, {.weight = 60}};
    OPXItem a[8], b[8];
    OPXRandom one = opx_random_make(3), two = opx_random_make(3);
    int fangs = 0, rings = 0;
    for (int i = 0; i < 2000; i++) {
        const int n = opx_loot_roll(&one, WOLF, 4, 1, false, a, 8);
        CHECK(n == opx_loot_roll(&two, WOLF, 4, 1, false, b, 8) && memcmp(a, b, sizeof(OPXItem) * (size_t)n) == 0);
        CHECK(n >= 1 && strcmp(a[0].id, "pelt") == 0 && a[0].count == 1);
        if (n > 1 && strcmp(a[1].id, "fang") == 0) { fangs++; CHECK(a[1].count == 1 || a[1].count == 2); }
        if (n > 1 && strcmp(a[1].id, "ring") == 0) rings++;
    }
    CHECK(abs(fangs - 600) < 90 && abs(rings - 200) < 60);
    CHECK(opx_loot_roll(&one, WOLF, 3, 20, true, a, 8) == 3);         // one of each at most
    CHECK(opx_loot_roll(&one, WOLF, 3, 20, false, a, 8) == 8);        // never more than there is room for
}

int main(void) {
    OPXItems items = {0};
    CHECK(opx_items_parse(&items, JSON) && !opx_items_parse(&items, "[1]") && !opx_items_parse(&items, "{"));
    test_kinds(&items);
    test_bag(&items);
    test_grid(&items);
    test_loot();
    opx_items_free(&items);
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
