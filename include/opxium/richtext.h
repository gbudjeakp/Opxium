#ifndef OPXIUM_RICHTEXT_H
#define OPXIUM_RICHTEXT_H

#include "ui_renderer.h"
#include <stdbool.h>

// Text with colours, pictures, keys and movement inside a line, letters that appear one by one, and a
// list of messages that scrolls. For your ui function, next to widgets.h.
//
//   opx_ui_rich("The [accent]old key[/] fits. Press [key:use] to [shake]run[/]!");
//
//   [accent] [danger] [success] [warning] [muted] [#FF8800]     a colour
//   [big] [small] [title]                                       a size
//   [shake] [wave]                                              moving letters
//   [/]                                                         back to how it was before the last of these
//   [icon:coin]         a picture given with opx_ui_icon
//   [key:use]           what the action "use" is on, for what the player holds now: J on a keyboard, X on
//                       a gamepad. Drawn as a key, or as the picture given to opx_ui_icon for its name
//   [wait:0.5]          a typewriter waits here
//   [[                  a [
//
// Anything else in brackets is shown as it is written. \n starts a new line. It is as wide as its text,
// at most the screen; opx_ui_width(300) before it makes it wrap there.

void opx_ui_rich(const char* format, ...);

// A picture for [icon:name], or for a key or button: the name as in controls.json ("Gamepad:A", "J").
// Up to 128. Giving a name again replaces it.
void opx_ui_icon(const char* name, OPXUIPicture picture);

// ── Letter by letter ──────────────────────────────────────────────────────────
//   static OPXTypewriter typing = {.speed = 40};
//   if (opx_typewriter(&typing, line, dt)) opx_sound_play_once(engine->audio, blip);
//   opx_ui_rich_typed(&typing, line);
//   if (pressed) { if (typing.done) next_line(); else opx_typewriter_finish(&typing); }

typedef struct {
    float    speed;     // letters a second; 0 is 40
    float    shown;     // how many are
    float    hold;      // seconds it still waits
    bool     done;
    uint32_t text;      // which text, so that another begins from the start
} OPXTypewriter;

// Goes on, with a little rest after . , ! and ?. True when a letter that is not a space appeared.
bool opx_typewriter(OPXTypewriter* t, const char* text, float dt);
void opx_typewriter_finish(OPXTypewriter* t);
void opx_ui_rich_typed(const OPXTypewriter* t, const char* text);   // as is, not a format; room is kept for all of it

// ── Messages ──────────────────────────────────────────────────────────────────
//   static OPXLog messages;                                   // zeroes are an empty one
//   opx_log(&messages, "You take [accent]%d gold[/].", n);
//   opx_ui_log(&messages, 320, 140);

#define OPX_LOG_LINES 100
#define OPX_LOG_TEXT  200

typedef struct {
    char lines[OPX_LOG_LINES][OPX_LOG_TEXT];
    int  count, first;      // a ring: the oldest gives way
    float end;              // where the list ended when it was last shown
} OPXLog;

void opx_log(OPXLog* log, const char* format, ...);
// Stays at the newest, unless the player has scrolled up
void opx_ui_log(OPXLog* log, float width, float height);

// ── Scripts written from right to left ────────────────────────────────────────
// All text of the UI comes out right in Hebrew and Arabic too, also mixed with numbers and Latin words:
// letters are put in the order they are seen, and Arabic ones joined. The font has to have them (add one
// with opx_assets_font; a font that is missing a letter borrows it from the others). Set rightToLeft in
// opx_ui_theme() to line text up on the right.

// The letters as they are seen from left to right. Returns how many, at most `most`.
int  opx_text_visual(const char* text, int length, uint32_t* out, int most);
bool opx_text_is_rtl(const char* text, int length);   // the first letter with a direction goes to the left

#endif // OPXIUM_RICHTEXT_H
