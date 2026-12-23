#include "ui/hud.h"
#include "scripts/features.h"
#include <stdio.h>
#include <string.h>

// Page 10: a story written in a text file (assets/story/road.story, see story.h), played with the
// numbers of a character (stats.h): checks that show their odds, gear that adds to stats and comes
// off again, levels from experience, and menu screens that open over each other.

enum { MENU_MAIN, MENU_OPTIONS, MENU_ABOUT };

typedef struct { const char* name; const char* stat; double add, percent; const char* gives; } Gear;

static const Gear GEAR[] = {
    {"Iron sword",    "strength", 3, 0,  "+3 strength"},
    {"Leather boots", "agility",  2, 0,  "+2 agility"},
    {"Lucky charm",   "agility",  0, 20, "+20% agility"},
    {"Oak shield",    "max_hp",   0, 25, "+25% health"},
};
#define GEAR_COUNT (int)(sizeof(GEAR) / sizeof(GEAR[0]))

static const char* const SHOWN[] = {"strength", "agility", "hp", "max_hp", "gold"};
#define SHOWN_COUNT (int)(sizeof(SHOWN) / sizeof(SHOWN[0]))

static void make_hero(StoryPage* s) {
    opx_stats_free(&s->hero);
    opx_stat_set(&s->hero, "strength", 10);
    opx_stat_set(&s->hero, "agility", 11);
    opx_stat_set(&s->hero, "max_hp", 20);
    opx_stat_set(&s->hero, "hp", 20);
    opx_stat_limit_by(&s->hero, "hp", 0, "max_hp");
    opx_stat_set(&s->hero, "gold", 30);
    opx_stat_limit(&s->hero, "gold", 0, 9999);
    for (int i = 0; i < GEAR_COUNT; i++) s->worn[i] = false;
    s->xp = opx_xp_make(30, 1.6);
    s->xpSeen = 0;
}

bool story_page_init(StoryPage* s, OpxiumEngine* engine) {
    memset(s, 0, sizeof(*s));
    make_hero(s);
    s->story = opx_story_open(engine, "story/road.story");
    if (s->story) opx_story_use_stats(s->story, &s->hero);
    s->music = s->effects = s->ui = 1.0f;
    return true;   // the page says so if the story could not be read
}

void story_page_shutdown(StoryPage* s) {
    opx_story_free(s->story);
    opx_stats_free(&s->hero);
}

void story_page_update(StoryPage* s, OpxiumEngine* engine) {
    (void)engine;
    if (!s->story) return;
    opx_story_reload_if_changed(s->story);
    // Experience the story gave since last time goes into levels; each level makes the hero stronger
    double xp = opx_story_get(s->story, "xp");
    if (xp > s->xpSeen) {
        int up = opx_xp_add(&s->xp, xp - s->xpSeen);
        for (int i = 0; i < up; i++) {
            opx_stat_change(&s->hero, "max_hp", 4);
            opx_stat_change(&s->hero, "hp", 4);
            opx_stat_change(&s->hero, "agility", 1);
            opx_ui_toast("Level %d! +4 health, +1 agility", s->xp.level);
        }
    }
    s->xpSeen = xp;
    OPXCheck check;
    if (opx_story_last_check(s->story, &check) && opx_story_passage(s->story) != s->checkedAt) {
        snprintf(s->log, sizeof(s->log), "Rolled %d against %d%%: %s", (int)(check.roll * 100), (int)(check.chance * 100 + 0.5f),
                 check.critical ? "a great success" : check.success ? "passed" : "failed");
        s->checkedAt = opx_story_passage(s->story);
    }
}

static void sheet(StoryPage* s) {
    static const char* const TABS[] = {"Stats", "Gear", "Log"};
    OPX_UI_SCREEN_PANEL(OPX_UI_TOP_RIGHT) {
        OPX_UI_ROW() {
            opx_ui_title("Rowan");
            opx_ui_grow();
            if (opx_ui_button_styled("Menu", OPX_UI_GHOST)) opx_menu_open(&s->menu, MENU_MAIN);
        }
        opx_ui_small("Level %d, %.0f of %.0f experience", s->xp.level, s->xp.xp, opx_xp_needed(&s->xp));
        opx_ui_width(340);
        opx_ui_progress((float)opx_xp_progress(&s->xp));
        opx_ui_width(340);
        opx_ui_tabs(&s->tab, TABS, 3);
        if (s->tab == 0) {
            static const char* const HEADS[] = {"Stat", "Base", "Now"};
            static const float WIDTHS[] = {0, 70, 70};
            opx_ui_width(340);
            opx_ui_table_begin(HEADS, WIDTHS, 3);
            for (int i = 0; i < SHOWN_COUNT; i++) {
                opx_ui_table_row(false);
                opx_ui_table_cell("%s", SHOWN[i]);
                opx_ui_table_cell("%.0f", opx_stat_base(&s->hero, SHOWN[i]));
                opx_ui_table_cell("%.0f", opx_stat(&s->hero, SHOWN[i]));
            }
            opx_ui_table_end();
        } else if (s->tab == 1) {
            static const char* const HEADS[] = {"Item", "Gives", ""};
            static const float WIDTHS[] = {0, 120, 50};
            opx_ui_width(340);
            opx_ui_table_begin(HEADS, WIDTHS, 3);
            for (int i = 0; i < GEAR_COUNT; i++) {
                if (opx_ui_table_row(s->worn[i])) {   // a click puts it on or takes it off
                    s->worn[i] = !s->worn[i];
                    if (s->worn[i]) opx_stat_modify(&s->hero, GEAR[i].stat, GEAR[i].name, GEAR[i].add, GEAR[i].percent);
                    else opx_stat_unmodify(&s->hero, GEAR[i].name);
                    opx_story_go(s->story, opx_story_passage(s->story));   // odds on screen change with the gear
                }
                opx_ui_table_cell("%s", GEAR[i].name);
                opx_ui_table_cell("%s", GEAR[i].gives);
                opx_ui_table_cell("%s", s->worn[i] ? "worn" : "");
            }
            opx_ui_table_end();
            opx_ui_small("Click a row to put it on or take it off");
        } else {
            opx_ui_text("%s", s->log[0] ? s->log : "No checks yet");
            opx_ui_small("A check rolls a stat against a difficulty:");
            opx_ui_small("50%% when equal, 5%% more for each point");
        }
    }
}

static void menus(StoryPage* s, OpxiumEngine* engine) {
    if (opx_ui_menu_begin(&s->menu, MENU_MAIN, "Menu")) {
        if (opx_ui_button("Options")) opx_menu_open(&s->menu, MENU_OPTIONS);
        if (opx_ui_button("About this page")) opx_menu_open(&s->menu, MENU_ABOUT);
        if (opx_ui_button_styled("Start the story again", OPX_UI_DANGER)) {
            make_hero(s);
            if (s->story) opx_story_restart(s->story);
            s->log[0] = '\0';
            opx_menu_close(&s->menu);
        }
        opx_ui_end();
    }
    if (opx_ui_menu_begin(&s->menu, MENU_OPTIONS, "Options")) {
        if (opx_ui_slider("Music", &s->music, 0, 1)) opx_audio_set_group_volume(engine->audio, OPX_AUDIO_MUSIC, s->music);
        if (opx_ui_slider("Effects", &s->effects, 0, 1)) opx_audio_set_group_volume(engine->audio, OPX_AUDIO_EFFECTS, s->effects);
        if (opx_ui_slider("Menu sounds", &s->ui, 0, 1)) opx_audio_set_group_volume(engine->audio, OPX_AUDIO_UI, s->ui);
        opx_ui_small("Each slider turns one group of sounds up or down");
        opx_ui_end();
    }
    if (opx_ui_menu_begin(&s->menu, MENU_ABOUT, "About")) {
        opx_ui_text("The story is assets/story/road.story.");
        opx_ui_text("Change it while this runs: it reloads.");
        opx_ui_small("Escape goes back one screen");
        opx_ui_end();
    }
}

void story_page_ui(StoryPage* s, OpxiumEngine* engine) {
    OPX_UI_SCREEN_PANEL(OPX_UI_BOTTOM_LEFT) {
        if (!s->story) {
            opx_ui_text("assets/story/road.story could not be read");
        } else {
            opx_ui_small("%s", opx_story_passage(s->story));
            opx_ui_story(s->story);
            if (opx_story_ended(s->story) && opx_ui_button_styled("Start again", OPX_UI_PRIMARY)) {
                make_hero(s);
                opx_story_restart(s->story);
            }
        }
    }
    sheet(s);
    menus(s, engine);
}
