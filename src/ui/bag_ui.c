#include "opxium/bag_ui.h"
#include "widgets_internal.h"
#include <stdio.h>
#include <string.h>

static int taken(const OPXBagView* v, int there) {
    return v->part < 0 ? (there + 1) / 2 : v->part == 0 || v->part > there ? there : v->part;
}

static void face(const OPXBagView* v, const OPXItemDef* def, const OPXItem* item, float w, float h, int count, int16_t z) {
    const OPXUITheme* theme = opx_ui_theme();
    OPXUIPicture p = v->picture ? v->picture(v->game, item) : (OPXUIPicture){0};
    if (v->picture && (p.src.w > 0 || p.texture.id != 0)) {
        // As large as fits, in its own shape
        const float pw = p.src.w > 0 ? p.src.w : w, ph = p.src.h > 0 ? p.src.h : h;
        const float scale = (w - 6) / pw < (h - 6) / ph ? (w - 6) / pw : (h - 6) / ph;
        opx_ui_image(p, pw * scale, ph * scale);
    } else {
        char shown[40];
        const int letters = (int)((w - 4) / ((float)theme->smallSize * 0.52f));
        snprintf(shown, sizeof(shown), "%.*s", letters < 1 ? 1 : letters > 39 ? 39 : letters, item->label[0] ? item->label : def && def->name[0] ? def->name : item->id);
        for (size_t n = strlen(shown); n > 0 && ((unsigned char)shown[n - 1] >= 0x80); n--) shown[n - 1] = '\0';   // no half letters
        opx_ui_label(shown, theme->smallSize, theme->text, theme->font);
    }
    if (count > 1) {
        CLAY_AUTO_ID({.floating = {.attachTo = CLAY_ATTACH_TO_PARENT, .attachPoints = {CLAY_ATTACH_POINT_RIGHT_BOTTOM, CLAY_ATTACH_POINT_RIGHT_BOTTOM},
                                   .offset = {-3, 0}, .zIndex = z, .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH}})
            opx_ui_label(opx_ui_string("%d", count).chars, theme->smallSize, theme->text, theme->font);
    }
}

static void put_down(OPXBagView* v, OPXBag* bag, int slot) {
    opx_bag_move(v->from, v->slot, bag, slot, v->count >= v->from->slots[v->slot].count ? 0 : v->count);
    v->from = NULL;
}

int opx_ui_bag(OPXBagView* v, const char* idText, OPXBag* bag, int columns) {
    const OPXUITheme* theme = opx_ui_theme();
    const OPXUIInput* in = opx_widgets_in();
    const float cell = v->cell > 0 ? v->cell : 44, gap = 3;
    const int across = bag->gridW > 0 ? bag->gridW : columns > 0 ? columns : 1;
    int used = -1;
    // What was in the hand may be gone: the game took it, or the bag was sorted
    if (v->from && (v->slot >= v->from->slotCount || v->from->slots[v->slot].count < 1)) v->from = NULL;
    OPXItem hand = v->from ? v->from->slots[v->slot] : (OPXItem){0};
    if (v->from) hand.count = v->count;

    const Clay_ElementId whole = CLAY_SID(opx_widgets_store(idText, (int)strlen(idText)));
    CLAY(whole, {.layout = {.layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = (uint16_t)gap}})
    for (int row = 0; row * across < bag->slotCount; row++)
        CLAY_AUTO_ID({.layout = {.childGap = (uint16_t)gap}})
        for (int i = row * across; i < (row + 1) * across && i < bag->slotCount; i++) {
            const Clay_ElementId id = CLAY_SIDI(opx_widgets_store(idText, (int)strlen(idText)), (uint32_t)i + 1);
            const OPXPress p = opx_widgets_press(id);
            int slot = opx_bag_slot_at(bag, i);
            const OPXItem* item = slot >= 0 && bag->slots[slot].count > 0 ? &bag->slots[slot] : NULL;

            if (p.hovered && in->mouseClicked && item && !v->from) {
                v->from = bag; v->slot = slot; v->count = taken(v, item->count); v->dragged = true;
                v->at = vec2(in->mouseX, in->mouseY);
                v->landed = false;
                hand = *item;
                hand.count = v->count;
            } else if (v->from && v->dragged && p.hovered && in->mouseReleased) {
                v->landed = true;
                const bool still = vec2_dist(v->at, vec2(in->mouseX, in->mouseY)) < 5;
                if (v->from == bag && v->slot == slot) {   // where it was: a click, unless it went round and came back
                    if (still) used = slot;
                    v->from = NULL;
                } else put_down(v, bag, slot >= 0 ? slot : i);
            } else if (p.focused && p.clicked) {
                if (!v->from && item) {
                    v->from = bag; v->slot = slot; v->count = taken(v, item->count); v->dragged = false;
                } else if (v->from && v->from == bag && v->slot == slot) {
                    used = slot;
                    v->from = NULL;
                } else if (v->from) put_down(v, bag, slot >= 0 ? slot : i);
            }
            slot = opx_bag_slot_at(bag, i);   // it may have changed just now
            item = slot >= 0 && bag->slots[slot].count > 0 ? &bag->slots[slot] : NULL;

            const bool over = p.hovered || p.focused;
            const bool no = v->from && over && !opx_bag_fits(bag, i, &hand, v->from == bag && hand.count >= bag->slots[v->slot].count ? v->slot : -1) && !item;
            const bool lifted = item && v->from == bag && v->slot == slot;
            CLAY(id, {.layout = {.sizing = {CLAY_SIZING_FIXED(cell), CLAY_SIZING_FIXED(cell)}, .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
                      .backgroundColor = no ? opx_ui_fade(theme->danger, 0.5f) : over ? theme->controlHover : theme->control,
                      .cornerRadius = CLAY_CORNER_RADIUS(theme->radius * 0.5f),
                      .border = {.color = p.focused ? theme->focus : theme->panelBorder, .width = CLAY_BORDER_OUTSIDE(p.focused ? 2 : 1)}}) {
                if (item && slot == i) {
                    const OPXItemDef* def = opx_items_find(bag->items, item->id);
                    const int w = bag->gridW > 0 && def && def->w > 1 ? def->w : 1, h = bag->gridW > 0 && def && def->h > 1 ? def->h : 1;
                    const float pw = (float)w * (cell + gap) - gap, ph = (float)h * (cell + gap) - gap;
                    const int left = lifted ? item->count - v->count : item->count;
                    if (left > 0 && w * h == 1) face(v, def, item, pw, ph, left, (int16_t)(opx_widgets_z() + 1));
                    else if (left > 0)   // over the cells it covers
                        CLAY_AUTO_ID({.layout = {.sizing = {CLAY_SIZING_FIXED(pw), CLAY_SIZING_FIXED(ph)}, .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
                                      .backgroundColor = opx_ui_fade(theme->controlHover, 0.9f), .cornerRadius = CLAY_CORNER_RADIUS(theme->radius * 0.5f),
                                      .floating = {.attachTo = CLAY_ATTACH_TO_PARENT, .zIndex = (int16_t)(opx_widgets_z() + 1), .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH}})
                            face(v, def, item, pw, ph, left, (int16_t)(opx_widgets_z() + 2));
                }
            }
            if (p.hovered && item && !v->from) {
                const OPXItemDef* def = opx_items_find(bag->items, item->id);
                char more[256] = "";
                if (v->about) v->about(v->game, item, more, sizeof(more));
                opx_ui_tooltip("%s%s%s", item->label[0] ? item->label : def ? def->name : item->id, more[0] ? "\n" : "", more);
            }
        }
    return used;
}

bool opx_ui_bag_hand(OPXBagView* v) {
    const OPXUIInput* in = opx_widgets_in();
    if (!v->from) { v->landed = false; return false; }
    if (v->dragged && !in->mouseDown) {   // let go: no bag took it
        const bool outside = !v->landed && !opx_widgets_over();
        v->landed = false;
        v->lastFrom = v->from;
        v->lastSlot = v->slot;
        v->from = NULL;
        return outside;
    }
    const OPXItem* item = &v->from->slots[v->slot];
    if (item->count < 1) { v->from = NULL; return false; }
    if (v->dragged && vec2_dist(v->at, vec2(in->mouseX, in->mouseY)) < 5) return false;
    const float cell = v->cell > 0 ? v->cell : 44;
    const Clay_Vector2 at = v->dragged ? (Clay_Vector2){in->mouseX - cell * 0.5f, in->mouseY - cell * 0.5f} : (Clay_Vector2){16, 16};
    CLAY_AUTO_ID({.layout = {.sizing = {CLAY_SIZING_FIXED(cell), CLAY_SIZING_FIXED(cell)}, .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
                  .floating = {.attachTo = CLAY_ATTACH_TO_ROOT, .offset = at, .zIndex = 400, .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH}})
        face(v, opx_items_find(v->from->items, item->id), item, cell, cell, v->count, 401);
    return false;
}
