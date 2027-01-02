#ifndef OPXIUM_ACCESS_H
#define OPXIUM_ACCESS_H

#include <stdbool.h>

// Settings that let more people play. Show them in your options (opx_ui_access draws them all) and the
// engine follows them: bigger text, colours told apart by those who see fewer, less shaking and flashing,
// held actions that can be tapped, and the words of menus given to a screen reader.
//
//   if (opx_ui_button("Access")) opx_menu_open(&menu, MENU_ACCESS);
//   if (opx_ui_menu_begin(&menu, MENU_ACCESS, "Access")) { opx_ui_access(engine); opx_ui_end(); }
//   opx_access_load(engine);                        // once, at the start; opx_ui_access saves by itself

struct OpxiumEngine;

typedef enum {
    OPX_COLORS_NORMAL,
    OPX_COLORS_PROTAN,      // little or no red
    OPX_COLORS_DEUTAN,      // little or no green: the most common
    OPX_COLORS_TRITAN,      // little or no blue
} OPXColorHelp;

typedef struct {
    float        textScale;      // 1 is as the theme says, up to 2
    OPXColorHelp colors;         // shifts colours that would look the same to ones that do not, in the whole picture
    float        motion;         // 1 all, 0 none: shaking of the camera and of letters
    bool         noFlashes;      // for the game: opx_access()->noFlashes. Camera and letters are `motion`
    bool         tapToHold;      // actions named with opx_access_hold go on until pressed again
    bool         speak;          // says what is chosen in a menu
} OPXAccess;

OPXAccess* opx_access(void);     // the settings now
void opx_access_load(struct OpxiumEngine* engine);
void opx_access_save(struct OpxiumEngine* engine);
bool opx_ui_access(struct OpxiumEngine* engine);   // the controls for all of it; true when one changed

// This action is one that is held (run, aim, block). With tapToHold one press holds it, the next lets go.
void opx_access_hold(struct OpxiumEngine* engine, const char* action);

// For the engine, each frame before the world is drawn
void opx_access_frame(struct OpxiumEngine* engine);

// Says it aloud through the computer's own voice, over what it was saying, if the player wants that.
// macOS: say. Windows: the voice of .NET, through PowerShell. Linux: spd-say, if it is there.
void opx_access_say(const char* text);

#endif // OPXIUM_ACCESS_H
