#ifndef OPXIUM_WIDGETS_H
#define OPXIUM_WIDGETS_H

#include "clay_ui.h"
#include <clay.h>

// Ready-made UI: menus, settings screens and HUDs in a few lines, with one look for all of it. Call
// these from your ui function. They are built on Clay (see clay_ui.h), so the two can be mixed.
//
//   static void ui(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
//       Game* game = userData;
//       OPX_UI_SCREEN(OPX_UI_TOP_LEFT) {
//           opx_ui_meter("Health", game->health, 100, OPX_UI_HEX(0xE5484D));
//           opx_ui_text("Coins: %d", game->coins);
//       }
//       if (game->paused) OPX_UI_DIALOG("Paused") {
//           if (opx_ui_button("Resume")) game->paused = false;
//           opx_ui_slider("Music", &game->volume, 0, 1);
//           opx_ui_checkbox("Fullscreen", &game->fullscreen);
//           if (opx_ui_button_styled("Quit", OPX_UI_DANGER)) opxium_engine_request_quit(engine);
//       }
//   }
//
// Text is copied, so a buffer that is gone by the end of the function is fine, and the text
// functions take printf formats. Everything works with the mouse. In a dialog the arrow keys with
// Enter, and a gamepad's d-pad with A, work too: they move a highlight to the nearest control that
// way, in any layout. For a title screen without a dialog, turn that on with opx_ui_keys(true); it is off
// otherwise so that the keys that move your hero do not press buttons in the HUD.
//
// Two controls in one block with the same words need telling apart: put ## and anything after the
// words, which is not shown. opx_ui_button("Buy##sword"), opx_ui_button("Buy##shield").
//
// The blocks (OPX_UI_PANEL() { ... }) must be left at their closing brace: no return, break or goto
// out of one.

// ── Colours ───────────────────────────────────────────────────────────────────

#define OPX_UI_HEX(rgb)       ((Clay_Color){(float)(((rgb) >> 16) & 255), (float)(((rgb) >> 8) & 255), (float)((rgb) & 255), 255})
#define OPX_UI_RGBA(r, g, b, a) ((Clay_Color){(float)(r), (float)(g), (float)(b), (float)(a)})

Clay_Color opx_ui_mix(Clay_Color a, Clay_Color b, float t);   // a when t is 0, b when it is 1
Clay_Color opx_ui_fade(Clay_Color c, float alpha);            // the same colour, see-through (0 to 1)

// ── Theme: how everything looks ───────────────────────────────────────────────

typedef struct {
    Clay_Color text, textMuted, textOnAccent;
    Clay_Color panel, panelBorder, backdrop;   // backdrop: what dims the game behind a dialog
    Clay_Color control, controlHover, controlPressed;   // buttons, boxes and tracks
    Clay_Color accent, accentHover;            // the main colour: primary buttons, ticks, bars
    Clay_Color danger, success, warning;
    Clay_Color focus;                          // the ring round what the keys have chosen

    uint16_t font, titleFont;                  // from opx_assets_font; 0 is the engine's
    uint16_t textSize, titleSize, smallSize;
    float    radius;                           // of corners
    uint16_t padding;                          // inside panels
    uint16_t gap;                              // between things
    uint16_t controlHeight;                    // of buttons, fields and rows
    float    controlWidth;                     // of sliders, fields and bars
    float    borderWidth;
    float    margin;                           // from the edge of the screen
    bool     rightToLeft;                      // columns line up on the right (see richtext.h)
} OPXUITheme;

OPXUITheme opx_ui_theme_dark(void);    // the default
OPXUITheme opx_ui_theme_light(void);
// The theme in use, to change: opx_ui_theme()->accent = OPX_UI_HEX(0xFF8A00);
OPXUITheme* opx_ui_theme(void);

// ── Blocks that hold other things ─────────────────────────────────────────────

typedef enum {
    OPX_UI_TOP_LEFT,    OPX_UI_TOP,    OPX_UI_TOP_RIGHT,
    OPX_UI_LEFT,        OPX_UI_CENTER, OPX_UI_RIGHT,
    OPX_UI_BOTTOM_LEFT, OPX_UI_BOTTOM, OPX_UI_BOTTOM_RIGHT,
} OPXUIAnchor;

// What is inside goes from the top down, at a place on the screen (theme margin from its edges)
#define OPX_UI_SCREEN(anchor)  OPX_UI__BLOCK(opx_ui_screen_begin(anchor))
// The same in a panel: a card with a background, corners and padding
#define OPX_UI_SCREEN_PANEL(anchor) OPX_UI__BLOCK(opx_ui_screen_panel_begin(anchor))
// A panel where it is
#define OPX_UI_PANEL()         OPX_UI__BLOCK(opx_ui_panel_begin())
// Things side by side, or one above another
#define OPX_UI_ROW()           OPX_UI__BLOCK(opx_ui_row_begin())
#define OPX_UI_COLUMN()        OPX_UI__BLOCK(opx_ui_column_begin())
// A panel in the middle of the screen with a title, over the game, which is dimmed. While it is
// open nothing behind it can be clicked.
#define OPX_UI_DIALOG(title)   OPX_UI__BLOCK(opx_ui_dialog_begin(title))
// A list that scrolls when there is more in it than `height` pixels. It follows what the keys choose.
#define OPX_UI_SCROLL(height)  OPX_UI__BLOCK(opx_ui_scroll_begin(height))

// Scrolls the list so that the control made just before can be seen: the page a book was opened at, a line
// that was added at the end. Call it once, when that changes, or the player cannot scroll away.
void opx_ui_scroll_here(void);
// The same for any scrolling Clay element and one inside it: opx_ui_scroll_to(CLAY_ID("List"), CLAY_IDI("Row", 7))
void opx_ui_scroll_to(Clay_ElementId list, Clay_ElementId item);

// The same as functions; each begin needs an opx_ui_end
void opx_ui_screen_begin(OPXUIAnchor anchor);
void opx_ui_screen_panel_begin(OPXUIAnchor anchor);
void opx_ui_panel_begin(void);
void opx_ui_row_begin(void);
void opx_ui_column_begin(void);
void opx_ui_dialog_begin(const char* title);
void opx_ui_scroll_begin(float height);
void opx_ui_end(void);

// ── Text ──────────────────────────────────────────────────────────────────────

void opx_ui_text(const char* format, ...);
void opx_ui_title(const char* format, ...);
void opx_ui_small(const char* format, ...);                          // smaller and quieter
void opx_ui_text_colored(Clay_Color color, const char* format, ...);
void opx_ui_label(const char* text, uint16_t size, Clay_Color color, uint16_t font);
// Text that lasts until the end of the frame, for your own CLAY_TEXT
Clay_String opx_ui_string(const char* format, ...);

// ── Controls ──────────────────────────────────────────────────────────────────
// Each returns true when it was used this frame: clicked, or changed.

typedef enum { OPX_UI_NORMAL, OPX_UI_PRIMARY, OPX_UI_DANGER, OPX_UI_GHOST } OPXUIStyle;

bool opx_ui_button(const char* label);
bool opx_ui_button_styled(const char* label, OPXUIStyle style);
// A square button showing a picture (an icon); `id` tells it apart from the others
bool opx_ui_icon_button(const char* id, OPXUIPicture picture, float size);
bool opx_ui_checkbox(const char* label, bool* value);
bool opx_ui_toggle(const char* label, bool* value);                 // a switch
bool opx_ui_radio(const char* label, int* value, int option);       // *value becomes option
bool opx_ui_slider(const char* label, float* value, float min, float max);
bool opx_ui_slider_int(const char* label, int* value, int min, int max);
// One of several, with arrows on either side: < Normal >
bool opx_ui_choice(const char* label, int* index, const char* const* options, int count);
// A line to type into. Click it (or press Enter on it) to type; true on the frame Enter is
// pressed. Typing needs the engine (it uses engine->input).
bool opx_ui_text_field(const char* id, OPXTextField* field);

// ── Showing things ────────────────────────────────────────────────────────────

// A bar filled from 0 to 1
void opx_ui_progress(float fraction);
// A bar for health, mana, time: the label and "value / max" written on it
void opx_ui_meter(const char* label, float value, float max, Clay_Color color);
void opx_ui_image(OPXUIPicture picture, float width, float height);
// The frame an animation shows now, `scale` times its size
void opx_ui_art_image(const OPXArtPlayer* player, float scale);
void opx_ui_separator(void);
void opx_ui_space(float pixels);
// Takes all the room that is left in its row or column, pushing what follows to the far end
void opx_ui_grow(void);

// A box near the mouse while it is over the control made just before
void opx_ui_tooltip(const char* format, ...);
// A message in the corner of the screen that goes away by itself after a few seconds
void opx_ui_toast(const char* format, ...);

// ── Sizes and state ───────────────────────────────────────────────────────────

#define OPX_UI_FILL (-1.0f)
// The width of the next control or bar only; OPX_UI_FILL takes all the room there is
void opx_ui_width(float width);

// The keys and gamepad choose controls outside dialogs too (a title screen); off by default
void opx_ui_keys(bool on);

// How much letters, and anything of yours, should move: 1, or less for players who cannot stand it
// (see access.h)
float opx_ui_motion(void);

bool opx_ui_hovered(void);        // the mouse is over the control made just before
// The mouse is over a panel or control, so a click there is for the UI and not the game
bool opx_ui_wants_mouse(void);

// ── Turning controls off ──────────────────────────────────────────────────────

// Controls made after opx_ui_enabled(false) are greyed out and cannot be used, until
// opx_ui_enabled(true) or the next frame
void opx_ui_enabled(bool on);

// ── Lists, tabs and tables ────────────────────────────────────────────────────

// A row as wide as its column that can be chosen; true when clicked
bool opx_ui_list_item(const char* label, bool selected);
// Rows from an array; *selected becomes the one clicked. True when it changed.
bool opx_ui_list(int* selected, const char* const* items, int count);
// A row of tabs; *index is the open one. True when another was chosen.
bool opx_ui_tabs(int* index, const char* const* names, int count);

// A table with a heading row. widths in pixels, 0 for a column that shares what is left (NULL: all
// share). A row is opened by opx_ui_table_row, which is true when it is clicked, and closed by the
// next row or the end of the table.
//
//   const char* heads[] = {"Item", "Power", "Price"};
//   const float widths[] = {0, 80, 80};
//   opx_ui_table_begin(heads, widths, 3);
//   for (int i = 0; i < count; i++) {
//       if (opx_ui_table_row(i == chosen)) chosen = i;
//       opx_ui_table_cell("%s", items[i].name);
//       opx_ui_table_cell("%d", items[i].power);
//       opx_ui_table_cell("%d g", items[i].price);
//   }
//   opx_ui_table_end();
void opx_ui_table_begin(const char* const* headers, const float* widths, int columns);
bool opx_ui_table_row(bool selected);
void opx_ui_table_cell(const char* format, ...);
void opx_ui_table_end(void);

// ── Menu screens ──────────────────────────────────────────────────────────────
// Screens that open over each other (pause, then options, then controls) and go back in order. A
// screen is any number you choose. Escape, or the back button on a gamepad, goes back one; the keys
// and gamepad choose the controls on a menu screen.
//
//   enum { MENU_PAUSE, MENU_OPTIONS };
//   static OPXMenu menu;
//   if (opx_input_pressed(&engine->input, "pause") && !opx_menu_is_open(&menu)) opx_menu_open(&menu, MENU_PAUSE);
//   if (opx_ui_menu_begin(&menu, MENU_PAUSE, "Paused")) {
//       if (opx_ui_button("Options")) opx_menu_open(&menu, MENU_OPTIONS);
//       if (opx_ui_button("Quit")) opx_engine_quit(engine);
//       opx_ui_end();
//   }
//   if (opx_ui_menu_begin(&menu, MENU_OPTIONS, "Options")) { ... opx_ui_end(); }

#define OPX_MENU_DEPTH 16

typedef struct {
    int stack[OPX_MENU_DEPTH];
    int depth;
} OPXMenu;

void opx_menu_open(OPXMenu* menu, int screen);      // over the one open now
void opx_menu_replace(OPXMenu* menu, int screen);   // instead of the one open now
void opx_menu_back(OPXMenu* menu);                  // closes the top one
void opx_menu_close(OPXMenu* menu);                 // closes them all
int  opx_menu_screen(const OPXMenu* menu);          // the one on top, -1 for none
bool opx_menu_is_open(const OPXMenu* menu);
// True, with a panel open for its controls, when this screen is on top. Close it with opx_ui_end.
bool opx_ui_menu_begin(OPXMenu* menu, int screen, const char* title);

// ── Stories ───────────────────────────────────────────────────────────────────

struct OPXStory;
// The passage on screen of a story file (see story.h) in a box: its lines, then a button for each
// choice, with the odds of a check and what a locked choice needs. True when a choice was taken.
// Put it inside a screen or a dialog.
bool opx_ui_story(struct OPXStory* story);

// A colour over the whole screen, the game and every control (they cannot be clicked), this frame.
// For fades; opx_fade_out in shortcuts.h does it for you.
void opx_ui_cover(Clay_Color color);

// ── Used by the engine ────────────────────────────────────────────────────────

void opx_widgets_begin(const OPXUIInput* input, OPXInput* keyboard, OPXClayUI* ui, float width, float height, float dt);
void opx_widgets_end(float dt);   // inside the layout, before it ends: toasts

#define OPX_UI__BLOCK(begin) for (int opx_ui__once = ((begin), 0); opx_ui__once < 1; opx_ui__once++, opx_ui_end())

#endif // OPXIUM_WIDGETS_H
