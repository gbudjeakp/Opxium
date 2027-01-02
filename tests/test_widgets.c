// Unit tests for the ready-made UI controls: clicks, drags, keys, dialogs (no GPU or window needed)
#include "opxium/story.h"
#include "opxium/widgets.h"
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

static OPXUIRenderer renderer;
static OPXSpriteRenderer sprites;
static OPXClayUI clay;

static void start(void) {
    FILE* f = fopen("resources/fonts/default.ttf", "rb");
    if (!f) { fprintf(stderr, "Run the tests from the engine folder\n"); exit(1); }
    fseek(f, 0, SEEK_END);
    size_t size = (size_t)ftell(f);
    rewind(f);
    unsigned char* data = malloc(size);
    if (fread(data, 1, size, f) != size) exit(1);
    fclose(f);
    CHECK(opx_fonts_init(&renderer.fonts, 1024));
    CHECK(opx_fonts_add(&renderer.fonts, data, size) == 0);
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) renderer.mapped[i] = malloc(sizeof(OPXUIVertex) * OPX_UI_MAX_VERTICES);
    renderer.sprites = &sprites;
    CHECK(opx_clay_ui_init(&clay, &renderer, 800, 600));
}

typedef struct {
    bool  play, quit, sound, music, under;
    float volume;
    int   lives, difficulty, size;
    bool  dialog;
    bool  wanted;
    OPXTextField name;
    bool  named;
} Menu;

static const char* const LEVELS[] = {"Easy", "Normal", "Hard"};

static void frame(Menu* m, OPXUIInput input) {
    opx_uirender_begin(&renderer, 0, 800, 600, 1);
    opx_clay_ui_begin(&clay, &input, 800, 600, 1.0f / 60);
    OPX_UI_SCREEN(OPX_UI_TOP_LEFT) {                        // at (16, 16)
        m->play = opx_ui_button("Play");                     // 36 high
        opx_ui_tooltip("Starts the game");
        m->quit = opx_ui_button_styled("Quit", OPX_UI_DANGER);
        if (opx_ui_checkbox("Sound", &m->sound)) {}
        opx_ui_width(200);
        opx_ui_slider("Volume", &m->volume, 0, 1);
        opx_ui_slider_int("Lives", &m->lives, 1, 9);
        opx_ui_choice("Difficulty", &m->difficulty, LEVELS, 3);
        opx_ui_toggle("Music", &m->music);
        opx_ui_radio("Small##size", &m->size, 0);
        opx_ui_radio("Large##size", &m->size, 1);
        m->named = opx_ui_text_field("name", &m->name);
        opx_ui_meter("HP", 30, 100, OPX_UI_HEX(0xE5484D));
        opx_ui_progress(0.5f);
        opx_ui_separator();
        opx_ui_small("v%d.%d", 1, 2);
    }
    OPX_UI_SCREEN_PANEL(OPX_UI_BOTTOM_RIGHT) {
        opx_ui_title("Panel");
        OPX_UI_ROW() { opx_ui_text("A"); opx_ui_grow(); opx_ui_text("B"); }
    }
    OPX_UI_SCREEN(OPX_UI_BOTTOM_LEFT) {
        m->under = opx_ui_button("Under");
    }
    if (m->dialog) OPX_UI_DIALOG("Paused") {
        opx_ui_text("Take a break");
        if (opx_ui_button("Resume")) m->dialog = false;
    }
    m->wanted = opx_ui_wants_mouse();
    opx_clay_ui_end(&clay, 1.0f / 60);
}

// Where a control ended up, found by the words drawn in it: the first letter's quad
static bool find_text_y(float* y) {
    *y = renderer.mapped[0][0].pos[1];
    return renderer.vertexCount > 0;
}

static void test_clicks(void) {
    Menu m = {.volume = 0.5f, .lives = 3};
    OPXUIInput none = {.mouseX = 700, .mouseY = 10};
    frame(&m, none);
    frame(&m, none);
    CHECK(!m.play && !m.wanted);
    float y;
    CHECK(find_text_y(&y));

    OPXUIInput over = {.mouseX = 30, .mouseY = 30};             // on "Play"
    frame(&m, over);
    CHECK(m.wanted);
    over.mouseDown = over.mouseClicked = true;
    frame(&m, over);
    CHECK(!m.play);                                              // not on the press...
    over.mouseClicked = false;
    over.mouseDown = false;
    over.mouseReleased = true;
    frame(&m, over);
    CHECK(m.play);                                               // ...on the release over it
    over.mouseReleased = false;
    frame(&m, over);
    CHECK(!m.play);                                              // once

    // Pressed on Play, let go somewhere else: nothing
    over.mouseDown = over.mouseClicked = true;
    frame(&m, over);
    OPXUIInput away = {.mouseX = 700, .mouseY = 10, .mouseReleased = true};
    frame(&m, away);
    CHECK(!m.play);
}

static void test_keys(void) {
    Menu m = {.volume = 0.5f, .lives = 3};
    OPXUIInput still = {.mouseX = 700, .mouseY = 10};
    OPXUIInput key = still;
    key.navDown = true;
    frame(&m, key);
    key.navDown = false; key.navAccept = true;
    frame(&m, key); frame(&m, key);
    CHECK(!m.play);                                              // the keys are the game's until asked
    opx_ui_keys(true);
    frame(&m, still);
    key = still;
    key.navDown = true;
    frame(&m, key);                                              // shows the highlight, on Play
    key.navDown = false;
    key.navAccept = true;
    frame(&m, key);
    CHECK(m.play);
    key.navAccept = false;

    // Down twice more: Quit, then Sound; Enter ticks it
    key.navDown = true; frame(&m, key); frame(&m, key);
    key.navDown = false; key.navAccept = true; frame(&m, key);
    CHECK(m.sound && !m.quit);
    key.navAccept = false;

    key.navDown = true; frame(&m, key);                          // Volume
    key.navDown = false; key.navRight = true; frame(&m, key);
    CHECK(fabsf(m.volume - 0.55f) < 1e-4f);
    key.navRight = false;

    key.navDown = true; frame(&m, key);                          // Lives
    key.navDown = false; key.navLeft = true; frame(&m, key); frame(&m, key);
    CHECK(m.lives == 1);
    frame(&m, key);
    CHECK(m.lives == 1);                                         // stops at the end
    key.navLeft = false;

    key.navDown = true; frame(&m, key);                          // Difficulty: wraps round
    key.navDown = false; key.navLeft = true; frame(&m, key);
    CHECK(m.difficulty == 2);
    key.navLeft = false; key.navRight = true; frame(&m, key);
    CHECK(m.difficulty == 0);
    key.navRight = false;

    key.navDown = true; frame(&m, key);                          // Music
    key.navDown = false; key.navRight = true; frame(&m, key);
    CHECK(m.music);
    key.navRight = false;

    key.navDown = true; frame(&m, key);                          // Small, Large
    frame(&m, key);
    key.navDown = false; key.navAccept = true; frame(&m, key);
    CHECK(m.size == 1);
    key.navAccept = false;

    key.navUp = true; frame(&m, key);                            // back up to Small
    key.navUp = false; key.navAccept = true; frame(&m, key);
    CHECK(m.size == 0);
    opx_ui_keys(false);
}

// A grid beside a long list: the keys go where things are, and the list follows them
static int   picked;
static float listY;
static bool  show;
static void list_frame(OPXUIInput input) {
    uint32_t list = 0;
    opx_uirender_begin(&renderer, 0, 800, 600, 1);
    opx_clay_ui_begin(&clay, &input, 800, 600, 1.0f / 60);
    CLAY(CLAY_ID("All"), {.layout = {.childGap = 20, .padding = CLAY_PADDING_ALL(10)}}) {
        CLAY(CLAY_ID("Left"), {.layout = {.sizing = {CLAY_SIZING_FIXED(200), CLAY_SIZING_FIT(0)}, .layoutDirection = CLAY_TOP_TO_BOTTOM}}) {
            OPX_UI_SCROLL(120) {
                list = Clay_GetOpenElementId();
                for (int i = 0; i < 30; i++) {
                    if (opx_ui_button(opx_ui_string("Row %d", i).chars)) picked = i;
                    if (i == 20 && show) opx_ui_scroll_here();
                }
            }
        }
        if (opx_ui_button("Beside")) picked = 100;
    }
    opx_clay_ui_end(&clay, 1.0f / 60);
    const Clay_ScrollContainerData at = Clay_GetScrollContainerData((Clay_ElementId){.id = list});
    listY = at.found ? at.scrollPosition->y : 1;
}

static void test_lists(void) {
    const OPXUIInput still = {.mouseX = 700, .mouseY = 500};
    OPXUIInput down = still, up = still, right = still, left = still, accept = still;
    down.navDown = up.navUp = right.navRight = left.navLeft = accept.navAccept = true;
    opx_ui_keys(true);
    list_frame(still); list_frame(still);
    list_frame(down);                                            // shows the highlight
    for (int i = 0; i < 10; i++) { list_frame(down); list_frame(still); }
    list_frame(accept);
    CHECK(picked == 10 && listY < -200);                         // and it was scrolled to
    const float there = listY;
    for (int i = 0; i < 10; i++) { list_frame(up); list_frame(still); }
    list_frame(accept);
    CHECK(picked == 0 && listY > there && listY > -10);
    list_frame(right); list_frame(still); list_frame(accept);
    CHECK(picked == 100);
    list_frame(left); list_frame(still); list_frame(accept);
    CHECK(picked == 0);
    opx_ui_keys(false);

    show = true;  list_frame(still);                             // straight to a row, without keys
    show = false; list_frame(still);
    CHECK(listY < there);
}

static void test_slider_drag(void) {
    Menu m = {.volume = 0.5f, .lives = 3};
    OPXUIInput still = {.mouseX = 700, .mouseY = 10};
    frame(&m, still);
    frame(&m, still);
    // Volume is the fourth thing down; find its track by dragging along the strip under its caption
    bool moved = false;
    for (float y = 100; y < 220 && !moved; y += 4) {
        OPXUIInput at = {.mouseX = 20, .mouseY = y};
        frame(&m, at);
        at.mouseDown = at.mouseClicked = true;
        frame(&m, at);
        at.mouseClicked = false;
        at.mouseX = 216 + 50;                                    // past the right end (200 wide from 16)
        frame(&m, at);
        moved = m.volume > 0.99f;
        at.mouseDown = false; at.mouseReleased = true;
        frame(&m, at);
        if (!moved) { m.volume = 0.5f; m.sound = false; m.lives = 3; }
    }
    CHECK(moved && m.volume == 1.0f);
}

static void test_dialog(void) {
    Menu m = {.volume = 0.5f, .lives = 3, .dialog = true};
    OPXUIInput still = {.mouseX = 700, .mouseY = 10};
    frame(&m, still);
    frame(&m, still);
    CHECK(m.wanted);                                             // a dialog takes the mouse everywhere

    // The button under the dialog cannot be clicked
    OPXUIInput under = {.mouseX = 40, .mouseY = 600 - 30};
    frame(&m, under);
    under.mouseDown = under.mouseClicked = true; frame(&m, under);
    under.mouseDown = under.mouseClicked = false; under.mouseReleased = true; frame(&m, under);
    CHECK(!m.under);

    // ...but with the dialog shut it can
    m.dialog = false;
    OPXUIInput again = {.mouseX = 40, .mouseY = 600 - 30};
    frame(&m, again); frame(&m, again);
    again.mouseDown = again.mouseClicked = true; frame(&m, again);
    again.mouseDown = again.mouseClicked = false; again.mouseReleased = true; frame(&m, again);
    CHECK(m.under);

    // The keys only reach what is in the dialog: the first control is Resume
    m.dialog = true;
    OPXUIInput key = still;
    frame(&m, key); frame(&m, key);
    key.navDown = true; frame(&m, key);
    key.navDown = false; key.navAccept = true; frame(&m, key);
    CHECK(!m.dialog && !m.play);
}

static void test_theme_and_text(void) {
    OPXUITheme* t = opx_ui_theme();
    CHECK(t->textSize > 0 && t->controlHeight > 0);
    OPXUITheme light = opx_ui_theme_light();
    CHECK(light.panel.r > t->panel.r);
    Clay_Color c = OPX_UI_HEX(0x336699);
    CHECK(c.r == 0x33 && c.g == 0x66 && c.b == 0x99 && c.a == 255);
    Clay_Color mid = opx_ui_mix(OPX_UI_HEX(0x000000), OPX_UI_HEX(0xFFFFFF), 0.5f);
    CHECK(fabsf(mid.r - 127.5f) < 0.01f);
    CHECK(opx_ui_fade(c, 0.5f).a == 127.5f);

    Menu m = {.volume = 0.5f, .lives = 3};
    OPXUIInput still = {.mouseX = 700, .mouseY = 10};
    opx_uirender_begin(&renderer, 0, 800, 600, 1);
    opx_clay_ui_begin(&clay, &still, 800, 600, 1.0f / 60);
    char temp[32];
    snprintf(temp, sizeof(temp), "Score %d", 42);
    Clay_String s = opx_ui_string("%s!", temp);
    memset(temp, 0, sizeof(temp));                               // the copy outlives the buffer
    CHECK(s.length == 9 && memcmp(s.chars, "Score 42!", 9) == 0);
    for (int i = 0; i < 200; i++) opx_ui_toast("Saved %d", i);  // many: the oldest go
    opx_ui_panel_begin();                                        // never ended: tidied up at the end
    opx_clay_ui_end(&clay, 1.0f / 60);
    for (int i = 0; i < 240; i++) frame(&m, still);              // four seconds: the toasts are gone
    CHECK(renderer.vertexCount > 0);
}

// ── Menu screens, tabs, lists, tables, turned-off controls and stories ──────────

enum { SCREEN_PAUSE, SCREEN_OPTIONS };

typedef struct {
    OPXMenu    menu;
    int        tab, item, row;
    bool       locked, options, resumed;
    OPXStory*  story;
    bool       chose;
} Screens;

static void screens_frame(Screens* s, OPXUIInput input) {
    static const char* const tabs[] = {"Sound", "Video", "Keys"};
    static const char* const items[] = {"Sword", "Shield", "Potion"};
    static const char* const heads[] = {"Name", "Gold"};
    static const float widths[] = {0, 60};
    opx_uirender_begin(&renderer, 0, 800, 600, 1);
    opx_clay_ui_begin(&clay, &input, 800, 600, 1.0f / 60);
    if (opx_ui_menu_begin(&s->menu, SCREEN_PAUSE, "Paused")) {       // slot 0: Close
        opx_ui_enabled(false);
        s->locked = opx_ui_button("Locked");                          // no slot: cannot be chosen
        opx_ui_enabled(true);
        s->options = opx_ui_button("Options");                        // slot 1
        if (s->options) opx_menu_open(&s->menu, SCREEN_OPTIONS);
        s->resumed = opx_ui_button("Resume");                         // slot 2
        opx_ui_end();
    }
    if (opx_ui_menu_begin(&s->menu, SCREEN_OPTIONS, "Options")) {    // slot 0: Back
        opx_ui_tabs(&s->tab, tabs, 3);                                // slots 1-3
        opx_ui_list(&s->item, items, 3);                              // slots 4-6
        opx_ui_table_begin(heads, widths, 2);
        for (int i = 0; i < 3; i++) {                                 // slots 7-9
            if (opx_ui_table_row(i == s->row)) s->row = i;
            opx_ui_table_cell("%s", items[i]);
            if (i != 1) opx_ui_table_cell("%d", (i + 1) * 10);        // a cell left out
        }
        opx_ui_table_end();
        opx_ui_end();
    }
    if (s->story) OPX_UI_DIALOG("Story") {
        s->chose = opx_ui_story(s->story);
    }
    opx_clay_ui_end(&clay, 1.0f / 60);
}

// Presses keys one frame at a time: d down, u up, l left, r right, a accept, b back, . nothing
static void keys(Screens* s, const char* presses) {
    for (const char* k = presses; *k; k++) {
        OPXUIInput in = {.mouseX = 790, .mouseY = 590};
        in.navDown = *k == 'd'; in.navUp = *k == 'u'; in.navLeft = *k == 'l'; in.navRight = *k == 'r';
        in.navAccept = *k == 'a'; in.navBack = *k == 'b';
        screens_frame(s, in);
    }
}

static void test_menus(void) {
    Screens s = {0};
    keys(&s, "..");
    CHECK(opx_menu_screen(&s.menu) == -1 && !opx_menu_is_open(&s.menu));
    opx_menu_open(&s.menu, SCREEN_PAUSE);
    keys(&s, "..dd");                     // the highlight shows, then moves past Locked to Options
    keys(&s, "a");
    CHECK(s.options && !s.locked && opx_menu_screen(&s.menu) == SCREEN_OPTIONS && s.menu.depth == 2);

    keys(&s, "..dr.");                    // the keys are still in use: down to the tabs, then right
    CHECK(s.tab == 1);
    keys(&s, "rrl.");                     // no tab past the last
    CHECK(s.tab == 1);
    keys(&s, "dda.");                     // the list: Sword, Shield
    CHECK(s.item == 1);
    keys(&s, "ddda.");                    // Potion, then the table's first, second row
    CHECK(s.row == 1);

    keys(&s, "b.");                       // Escape: back to the pause screen, one step only
    CHECK(opx_menu_screen(&s.menu) == SCREEN_PAUSE);
    keys(&s, "b.");
    CHECK(!opx_menu_is_open(&s.menu));
    opx_menu_open(&s.menu, SCREEN_PAUSE);
    opx_menu_replace(&s.menu, SCREEN_OPTIONS);
    CHECK(s.menu.depth == 1 && opx_menu_screen(&s.menu) == SCREEN_OPTIONS);
    opx_menu_close(&s.menu);
    CHECK(!opx_menu_is_open(&s.menu));

    // A story in a dialog: a locked choice cannot be taken, an open one can
    s.story = opx_story_parse("== start\n@Guard: Halt.\n* Pay [needs gold >= 5] -> in\n* Leave -> END\n== in\nYou are in.\n* Done -> END\n", "gate");
    CHECK(s.story != NULL);
    keys(&s, "..da");                     // the only stop is Leave: Pay has none
    CHECK(s.chose && opx_story_ended(s.story));
    opx_story_restart(s.story);
    opx_story_set(s.story, "gold", 5);
    opx_story_go(s.story, "start");
    keys(&s, "..dda.");                   // two stops now: round to Pay
    CHECK(strcmp(opx_story_passage(s.story), "in") == 0);
    opx_story_free(s.story);
}

int main(void) {
    start();
    test_clicks();
    test_keys();
    test_slider_drag();
    test_lists();
    test_dialog();
    test_theme_and_text();
    test_menus();
    opx_clay_ui_destroy(&clay);
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) free(renderer.mapped[i]);
    opx_fonts_destroy(&renderer.fonts);
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
