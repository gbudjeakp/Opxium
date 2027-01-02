#include "ui/hud.h"
#include "scripts/features.h"
#include <clay.h>
#include <stdio.h>
#include <string.h>

static const Clay_Color PANEL  = {16, 20, 34, 225};
static const Clay_Color BUTTON = {44, 54, 84, 255};
static const Clay_Color HOVER  = {70, 86, 130, 255};
static const Clay_Color TEXT   = {236, 240, 250, 255};
static const Clay_Color MUTED  = {168, 180, 208, 255};

// Clay reads text after this file is done with it, so it must point at memory that stays put
static Clay_String str(const char* text) {
    return (Clay_String){.isStaticallyAllocated = false, .length = (int32_t)strlen(text), .chars = text};
}

static void label(const char* text, uint16_t size, Clay_Color color) {
    CLAY_TEXT(str(text), CLAY_TEXT_CONFIG({.fontSize = size, .textColor = color}));
}

static bool button(int id, const char* text, float width, const OPXUIInput* input) {
    bool clicked = false;
    CLAY(CLAY_IDI("Button", (uint32_t)id), {
        .layout = {.sizing = {CLAY_SIZING_FIXED(width), CLAY_SIZING_FIT(0)}, .padding = {10, 10, 6, 6}},
        .backgroundColor = Clay_Hovered() ? HOVER : BUTTON,
    }) {
        clicked = Clay_Hovered() && input->mouseClicked;
        label(text, 16, TEXT);
    }
    return clicked;
}

static void draw_menu(Features* f, OpxiumEngine* engine, const OPXUIInput* input) {
    static const char* const ACTIONS[] = {"left", "right", "up", "down", "jump"};
    static char keys[5][32], name[OPX_TEXT_FIELD_MAX + 16], greeting[64];
    OPXInput* in = &engine->input;

    CLAY(CLAY_ID("Menu"), {
        .layout = {.sizing = {CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0)}, .padding = CLAY_PADDING_ALL(16), .childGap = 8,
                   .layoutDirection = CLAY_TOP_TO_BOTTOM},
        .backgroundColor = PANEL,
    }) {
        snprintf(greeting, sizeof(greeting), "Started %d time%s", f->visits, f->visits == 1 ? "" : "s");
        label("Controls: click one, then press a key", 18, TEXT);
        for (int i = 0; i < 5; i++) {
            CLAY(CLAY_IDI("Row", (uint32_t)i), {.layout = {.childGap = 10, .childAlignment = {.y = CLAY_ALIGN_Y_CENTER}}}) {
                CLAY(CLAY_IDI("Action", (uint32_t)i), {.layout = {.sizing = {CLAY_SIZING_FIXED(80), CLAY_SIZING_FIT(0)}}}) {
                    label(ACTIONS[i], 16, MUTED);
                }
                bool waiting = strcmp(f->rebinding, ACTIONS[i]) == 0;
                for (int a = 0; a < in->actionCount; a++)
                    if (strcmp(in->actions[a].name, ACTIONS[i]) == 0 && in->actions[a].bindingCount > 0)
                        opx_input_binding_name(&in->actions[a].bindings[0], keys[i], sizeof(keys[i]));
                if (button(i, waiting ? "press a key..." : keys[i], 180, input) && !f->editingName &&
                    opx_input_rebind(in, ACTIONS[i], 0))
                    snprintf(f->rebinding, sizeof(f->rebinding), "%s", ACTIONS[i]);
            }
        }
        if (button(10, "Back to the defaults", 270, input) && !f->rebinding[0]) {
            bool ok = opx_input_reset_player_map(in, &engine->project);
            snprintf(f->message, sizeof(f->message), "%s", ok ? "Controls reset" : "Could not reset the controls");
        }

        label("Name: click, type, press Enter", 18, TEXT);
        snprintf(name, sizeof(name), "%s%s", f->name.text, f->editingName ? "_" : "");
        if (button(11, name, 270, input) && !f->editingName && !f->rebinding[0]) {
            f->editingName = true;
            opx_input_text_begin(in, &f->name);
        }
        label(greeting, 16, MUTED);
        label(f->message, 16, MUTED);
    }
}

void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    (void)dt;
    Features* f = userData;
    static const char* const WORLD_NAMES[WORLD_KINDS] = {"island with rivers and biomes", "cave", "rooms and corridors"};
    static char info[128];

    static const char* const TITLES[PAGE_COUNT] = {
        "Movement: slopes, ladders, moving platforms, raycasts", "Worlds: generators and pathfinding",
        "Heights: a ladder, a lift and a ferry seen from above", "Crates: rigid bodies, friction and raycasts",
        "Machines: hinges, motors, springs, ropes and glue", "Particles: rain, fire, smoke and sparks",
        "Interface: pictures, round corners, scrolling and letters",
        "Toolkit: tile tools, autotiling, movers, a bounce pad and camera shake",
        "Widgets: ready-made controls", "Story: a story file, stats, checks and menu screens",
        "Fight: senses, turns to attack, a flow field, trails and lightning",
        "Night: isometric, lamps and shadows, a shockwave",
        "Storm: two views, weather, bags, trees that fade"};
    static const char* const HINTS[PAGE_COUNT] = {
        "Move, jump, climb with up and down", "Hold the mouse to walk.  R: next world",
        "Walk into the ladder to climb, off the top to go down", "Click to throw a ball.  R: build it up again",
        "Left and right drive the car.  Click to throw a ball.  R: build it up again",
        "Click for sparks", "Scroll the list, click a row",
        "Run, jump on the pad.  Click to throw.  R: a new level from a new seed",
        "Try everything; Reset opens a dialog", "Click a choice, try on gear, open the menu",
        "Move; click to swing; jump to dash, which they hear",
        "Move; click a tile; jump for a shockwave; F3 for the debug view and its sliders",
        "Move the left one; drag things between the bags; F4 for the console"};
    static char hint[192];
    snprintf(hint, sizeof(hint), "%s.  Tab: next page  F1: menu  F11: fullscreen", HINTS[f->page]);

    const OPXPlatformBody* h = &f->movement.hero;
    const OPXBody25* b = &f->heights.hero;
    switch (f->page) {
        case PAGE_WORLDS:
            snprintf(info, sizeof(info), "%s. Path: %d tiles, %d after smoothing", WORLD_NAMES[f->worlds.kind], f->worlds.routeLength,
                     f->worlds.pathLength);
            break;
        case PAGE_HEIGHTS:
            snprintf(info, sizeof(info), "Hero: %s, height %.1f", b->climbing ? "climbing" : !b->grounded ? "in the air"
                                                                 : b->platform ? "riding" : "on the ground", b->z);
            break;
        case PAGE_CRATES:
        case PAGE_MACHINES: {
            // Bodies at rest fall asleep and cost nothing. They are drawn darker.
            int moving = 0, asleep = 0;
            for (uint32_t i = 0; i < engine->physics.bodyCount; i++) {
                const OPXRigidBody* body = &engine->physics.bodies[i];
                if (body->active && !body->isStatic) { if (body->asleep) asleep++; else moving++; }
            }
            snprintf(info, sizeof(info), "Balls thrown: %d. In the way: %s. Awake: %d, asleep: %d", f->crates.thrown,
                     !f->crates.blocked ? "nothing" : engine->physics.bodies[f->crates.hit.body].isStatic ? "stone" : "something loose",
                     moving, asleep);
        } break;
        case PAGE_SPARKS:
            snprintf(info, sizeof(info), "%d particles", f->sparks.particles.count);
            break;
        case PAGE_INTERFACE:
            snprintf(info, sizeof(info), "%u letters drawn so far", engine->uiRenderer.fonts.glyphCount);
            break;
        case PAGE_TOOLKIT:
            snprintf(info, sizeof(info), "Seed %u. Bounces: %d. Balls thrown: %d", f->toolkit.seed, f->toolkit.bounces,
                     f->toolkit.ballCount);
            break;
        case PAGE_WIDGETS:
            snprintf(info, sizeof(info), "Mouse over the UI: %s", opx_ui_wants_mouse() ? "yes" : "no");
            break;
        case PAGE_STORY:
            snprintf(info, sizeof(info), "Passage \"%s\", %d choices. Menu screens open: %d",
                     f->story.story ? opx_story_passage(f->story.story) : "-",
                     f->story.story ? opx_story_choice_count(f->story.story) : 0, f->story.menu.depth);
            break;
        case PAGE_NIGHT: {
            const OPXTile* t = opx_tilemap_at(&f->night.map, f->night.picked.x, f->night.picked.y);
            if (t) snprintf(info, sizeof(info), "Tile %d, %d, height %d", f->night.picked.x, f->night.picked.y, t->height);
            else snprintf(info, sizeof(info), "No tile under the mouse");
        } break;
        case PAGE_STORM:
            snprintf(info, sizeof(info), "Rain %.0f%%, snow %.0f%%, fog %.0f%%", (double)f->storm.weather.now.rain * 100,
                     (double)f->storm.weather.now.snow * 100, (double)f->storm.weather.now.fog * 100);
            break;
        case PAGE_FIGHT:
            snprintf(info, sizeof(info), "Health %.0f. Felled: %d. Attacking now: %d of at most %d%s", opx_stat(&f->fight.stats, "health"),
                     f->fight.felled, f->fight.turns.count, f->fight.turns.most,
                     opx_effect_left(&f->fight.stats, "bitten") > 0 ? ". Bitten: slower for a while" : "");
            break;
        default:
            snprintf(info, sizeof(info), "Hero: %s", h->climbing ? "climbing" : h->onSlope ? "on a slope" : h->platform ? "riding a platform"
                                                     : h->grounded ? "on the ground" : "in the air");
            break;
    }

    CLAY(CLAY_ID("Root"), {.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)}, .padding = CLAY_PADDING_ALL(16),
                                      .childGap = 12, .layoutDirection = CLAY_TOP_TO_BOTTOM}}) {
        CLAY(CLAY_ID("Info"), {.layout = {.sizing = {CLAY_SIZING_FIT(0), CLAY_SIZING_FIT(0)}, .padding = CLAY_PADDING_ALL(12),
                                          .childGap = 4, .layoutDirection = CLAY_TOP_TO_BOTTOM},
                               .backgroundColor = PANEL}) {
            label(TITLES[f->page], 20, TEXT);
            label(info, 16, TEXT);
            label(hint, 14, MUTED);
        }
        if (f->menuOpen) draw_menu(f, engine, input);
        else if (f->page == PAGE_INTERFACE) interface_ui(&f->interface, engine, input);
    }
    if (!f->menuOpen && f->page == PAGE_WIDGETS) widgets_page_ui(&f->widgets, engine);
    if (!f->menuOpen && f->page == PAGE_STORY) story_page_ui(&f->story, engine);
    if (!f->menuOpen && f->page == PAGE_STORM) storm_ui(&f->storm, engine);
}
