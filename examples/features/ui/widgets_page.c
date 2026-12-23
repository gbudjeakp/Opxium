#include "ui/hud.h"
#include "scripts/features.h"
#include <math.h>
#include <string.h>

// Page 9: the ready-made controls (widgets.h). A settings panel, a HUD with bars, a dialog, a
// tooltip and messages that go away by themselves. Every control works with the mouse; in the
// dialog the arrow keys and Enter, or a gamepad, work as well.

static const char* const QUALITY[] = {"Low", "Medium", "High", "Ultra"};
static const char* const THEMES[]  = {"Dark", "Light"};

void widgets_page_ui(WidgetsPage* w, OpxiumEngine* engine) {
    (void)engine;
    // The HUD in the top right: bars that a game would fill from its state
    OPX_UI_SCREEN(OPX_UI_TOP_RIGHT) {
        opx_ui_meter("Health", w->health, 100, OPX_UI_HEX(0xE5484D));
        opx_ui_meter("Mana", w->mana, 50, OPX_UI_HEX(0x5E8CF2));
        opx_ui_width(220);
        opx_ui_progress(w->loading);
    }

    OPX_UI_SCREEN_PANEL(OPX_UI_CENTER) {
        opx_ui_title("Settings");
        opx_ui_small("Everything here is a line or two of C");
        opx_ui_separator();
        opx_ui_slider("Music", &w->music, 0, 1);
        opx_ui_slider("Effects", &w->effects, 0, 1);
        opx_ui_slider_int("Lives", &w->lives, 1, 9);
        opx_ui_choice("Quality", &w->quality, QUALITY, 4);
        if (opx_ui_choice("Theme", &w->theme, THEMES, 2))
            *opx_ui_theme() = w->theme ? opx_ui_theme_light() : opx_ui_theme_dark();
        opx_ui_checkbox("Show the timer", &w->timer);
        opx_ui_toggle("Screen shake", &w->shake);
        OPX_UI_ROW() {
            opx_ui_text("Hand");
            opx_ui_radio("Left##hand", &w->hand, 0);
            opx_ui_radio("Right##hand", &w->hand, 1);
        }
        OPX_UI_ROW() {
            opx_ui_text("Name");
            opx_ui_text_field("name", &w->name);
        }
        opx_ui_separator();
        OPX_UI_ROW() {
            if (opx_ui_button("Hurt")) w->health = fmaxf(w->health - 15, 0);
            opx_ui_tooltip("Takes 15 health away");
            if (opx_ui_button("Heal")) w->health = fminf(w->health + 25, 100);
            opx_ui_grow();
            if (opx_ui_button_styled("Save", OPX_UI_PRIMARY)) opx_ui_toast("Saved, %s", w->name.text[0] ? w->name.text : "player");
            if (opx_ui_button_styled("Reset", OPX_UI_DANGER)) w->dialog = true;
        }
    }

    if (w->timer)
        OPX_UI_SCREEN(OPX_UI_BOTTOM) { opx_ui_text("%.1f seconds", (double)w->time); }

    if (w->dialog) OPX_UI_DIALOG("Reset everything?") {
        opx_ui_text("Every setting goes back to how it was.");
        opx_ui_small("Arrow keys and Enter work here too");
        OPX_UI_ROW() {
            opx_ui_grow();
            if (opx_ui_button_styled("Cancel", OPX_UI_GHOST)) w->dialog = false;
            if (opx_ui_button_styled("Reset", OPX_UI_DANGER)) {
                widgets_page_reset(w);
                opx_ui_toast("Back to the start");
            }
        }
    }
}

void widgets_page_reset(WidgetsPage* w) {
    float time = w->time;
    memset(w, 0, sizeof(*w));
    w->time = time;
    w->health = 72;
    w->mana = 30;
    w->music = 0.6f;
    w->effects = 0.8f;
    w->lives = 3;
    w->quality = 2;
    w->shake = true;
    w->hand = 1;
    *opx_ui_theme() = opx_ui_theme_dark();
}

void widgets_page_update(WidgetsPage* w, float dt) {
    w->time += dt;
    w->loading = opx_ping_pong(w->time * 0.25f, 1);
    w->mana = fminf(w->mana + dt * 2, 50);
}
