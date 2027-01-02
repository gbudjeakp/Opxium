#ifndef OPXIUM_INPUT_H
#define OPXIUM_INPUT_H

#include "project.h"
#include "math.h"
#include "window.h"

#define OPX_MAX_ACTIONS  64
#define OPX_MAX_BINDINGS 8
#define OPX_MAX_AXES     16
#define OPX_ACTION_NAME_MAX 32

// ── Bindings ──────────────────────────────────────────────────────────────────

typedef enum {
    OPX_BIND_KEY,
    OPX_BIND_MOUSE,
    OPX_BIND_GAMEPAD,       // a gamepad button
    OPX_BIND_GAMEPAD_AXIS,  // a stick or trigger
    OPX_BIND_ACTION,        // axis pairs only: "Action:left" follows that action's bindings, so
                            // the axis changes with it when the player rebinds it
} OPXBindKind;

typedef struct {
    OPXBindKind kind;
    int         code; // GLFW key, mouse button, gamepad button, gamepad axis or action index
    int         sign; // sticks only: 1 or -1 for one direction, 0 for the whole stick
} OPXBinding;

typedef struct {
    char       name[OPX_ACTION_NAME_MAX];
    OPXBinding bindings[OPX_MAX_BINDINGS];
    int        bindingCount;
    bool       down;
    bool       wasDown;
    bool       waiting;     // pressed, and not answered with opx_action_use yet
    double     pressedAt;   // input->time of that press
    bool       held;        // one that is held, see opx_access_hold
    bool       latched;     // it goes on after a tap
    bool       touched;     // its key was down the frame before
} OPXAction;

// One source for an axis: either a stick or trigger, or a pair of buttons
typedef struct {
    bool       isPair;
    OPXBinding negative;    // pair only
    OPXBinding positive;    // the positive button, or the stick itself
} OPXAxisBinding;

typedef struct {
    char           name[OPX_ACTION_NAME_MAX];
    OPXAxisBinding bindings[OPX_MAX_BINDINGS];
    int            bindingCount;
    float          value;
} OPXAxis;

// ── Raw device state ──────────────────────────────────────────────────────────

#define OPX_MORE_PADS 3

// Everything read from the keyboard, mouse and gamepad for one frame. The engine fills this in;
// make your own for tests, replays or an AI player and pass it to opx_input_update_from.
typedef struct {
    bool     keys[GLFW_KEY_LAST + 1];
    bool     mouse[GLFW_MOUSE_BUTTON_LAST + 1];
    bool     hasPad;
    bool     padButtons[GLFW_GAMEPAD_BUTTON_LAST + 1];
    float    padAxes[GLFW_GAMEPAD_AXIS_LAST + 1];  // sticks -1..1 (up is negative), triggers 0..1
    struct { bool has, buttons[GLFW_GAMEPAD_BUTTON_LAST + 1]; float axes[GLFW_GAMEPAD_AXIS_LAST + 1]; } morePads[OPX_MORE_PADS];   // after the first
    Vec2     mousePosition;
    float    scroll;
    uint32_t typed[OPX_TYPED_MAX];                 // Unicode; 8, 13 and 27 are Backspace, Enter, Escape
    int      typedCount;
    double   time;                                 // seconds, for opx_action_buffered; any start will do
} OPXRawInput;

// ── Text entry ────────────────────────────────────────────────────────────────

#define OPX_TEXT_FIELD_MAX 128

typedef enum {
    OPX_TEXT_EDITING,
    OPX_TEXT_SUBMITTED,   // the player pressed Enter
    OPX_TEXT_CANCELLED,   // the player pressed Escape
} OPXTextState;

// A line of text the player is typing. Set `text` before opx_input_text_begin to start from it.
typedef struct {
    char         text[OPX_TEXT_FIELD_MAX];   // UTF-8, always ends in '\0'
    OPXTextState state;
} OPXTextField;

// ── Rebinding ─────────────────────────────────────────────────────────────────

typedef enum {
    OPX_REBIND_NONE,       // nobody asked
    OPX_REBIND_WAITING,    // show "press a key..."
    OPX_REBIND_DONE,       // the new binding is in place
    OPX_REBIND_CANCELLED,  // the player pressed Escape
} OPXRebindState;

// ── Input ─────────────────────────────────────────────────────────────────────

typedef enum { OPX_DEVICE_KEYBOARD, OPX_DEVICE_GAMEPAD } OPXInputDevice;   // the keyboard goes with the mouse

// Named actions and axes mapped to physical inputs by input/controls.json
typedef struct {
    GLFWwindow*    window;
    OPXAction      actions[OPX_MAX_ACTIONS];
    int            actionCount;
    OPXAxis        axes[OPX_MAX_AXES];
    int            axisCount;
    float          deadzone;       // stick movement smaller than this counts as none (default 0.15)

    Vec2           mouse;          // pointer position in logical window pixels, (0,0) at the top left
    float          scroll;         // mouse wheel movement this frame; up is positive
    double         time;           // when the devices were last read, in seconds

    OPXTextField*  textField;      // being typed into, or NULL
    OPXRebindState rebind;
    int            rebindAction, rebindSlot;
    bool           waitForRelease; // ignore everything until all buttons are up
    OPXInputDevice device;         // what the player used last
    bool           tapToHold;      // see access.h
} OPXInput;

void opx_input_init(OPXInput* input, GLFWwindow* window);

// Loads <project>/input/<file>. Returns false if missing or invalid (no actions are bound).
bool opx_input_load_map(OPXInput* input, const OPXProject* project, const char* file);

// Parses an action map from a JSON string (see the Input page of the docs for the format).
bool opx_input_parse_map(OPXInput* input, const char* json);

// Parses one binding name (case-insensitive): "Space", "A", "F5", "Mouse:Left", "Gamepad:A",
// "Gamepad:LeftX" (a whole stick axis), "Gamepad:LeftX+" (pushed right), "Gamepad:RightTrigger".
bool opx_input_parse_binding(const char* text, OPXBinding* out);

// The reverse: writes the binding's name, as used in controls.json. Good for "Press Space to jump".
void opx_input_binding_name(const OPXBinding* binding, char* out, size_t capacity);

// What an action is on, for the device the player used last: "press [J]" or "press [X]". `binding` gets the
// name as in controls.json, `shown` a short one for people ("Shift", "Left click", "LB"); either may be NULL.
// False, and "?", if it is on nothing. [key:jump] in richtext.h draws it.
bool opx_input_hint(const OPXInput* input, const char* action, char* binding, size_t bindingSize, char* shown, size_t shownSize);

// Call once per frame after polling window events (the engine does)
void opx_input_update(OPXInput* input);

// Reads the devices without using what they say
void opx_input_read(OPXInput* input, OPXRawInput* raw);

// Several players at one computer. Give each an OPXInput of its own, with opx_input_init(&p, NULL) and its
// own controls loaded, and bring it up to date every frame from what the engine has read:
//
//   opx_input_update_device(&player[0], &engine->rawInput, OPX_KEYBOARD_ONLY);
//   opx_input_update_device(&player[1], &engine->rawInput, 0);          // the first gamepad; up to 3
#define OPX_KEYBOARD_ONLY (-1)   // and the mouse
void opx_input_update_device(OPXInput* input, const OPXRawInput* raw, int pad);
int  opx_input_pads(const OPXRawInput* raw);      // how many gamepads there are, at most 4

// The same, but from your own device state instead of the real keyboard, mouse and gamepad
void opx_input_update_from(OPXInput* input, const OPXRawInput* raw);

// ── Reading input ─────────────────────────────────────────────────────────────
// Asking for a name that is not in controls.json prints a warning once and returns false or 0.

bool opx_action_down(const OPXInput* input, const char* action);     // held
bool opx_action_pressed(const OPXInput* input, const char* action);  // went down this frame
bool opx_action_released(const OPXInput* input, const char* action); // went up this frame

// Went down within the last `seconds`, and nobody has used it: a press just before the last blow
// ends still counts. Say opx_action_use when you act on it, or it would count again. This is real
// time, so a hit stop does not stretch it.
bool opx_action_buffered(const OPXInput* input, const char* action, float seconds);
void opx_action_use(OPXInput* input, const char* action);

// An axis from -1 to 1 (0 to 1 for triggers). Keys give the full -1 or 1.
float opx_axis(const OPXInput* input, const char* axis);

// Two axes as a direction, never longer than 1, so moving diagonally on a keyboard is not faster
Vec2 opx_axis2(const OPXInput* input, const char* xAxis, const char* yAxis);

// ── Typing ────────────────────────────────────────────────────────────────────

// Sends what the player types to `field` until Enter, Escape or opx_input_text_end. Actions and
// axes read as idle meanwhile, so typing a name does not walk the hero around. Check field->state
// each frame. `field` must stay alive until editing ends.
void opx_input_text_begin(OPXInput* input, OPXTextField* field);
void opx_input_text_end(OPXInput* input);

// ── Changing controls while the game runs ─────────────────────────────────────

// Starts listening: the next key, mouse button, gamepad button or stick push becomes binding
// number `slot` of `action` (a slot past the end adds one). Escape cancels. Actions and axes read
// as idle until it is over. False if there is no such action or slot.
bool opx_input_rebind(OPXInput* input, const char* action, int slot);

// How that is going. DONE and CANCELLED are reported once, then it goes back to NONE.
OPXRebindState opx_input_rebind_state(OPXInput* input);

// Another action that already uses this binding, or NULL. Handy for warning about clashes.
const char* opx_input_binding_user(const OPXInput* input, const OPXBinding* binding, const char* exceptAction);

// The player's own bindings are kept next to their saves, not in input/controls.json, so the
// game's defaults are never lost. The engine loads them at startup.
bool opx_input_save_player_map(const OPXInput* input, const OPXProject* project);
bool opx_input_load_player_map(OPXInput* input, const OPXProject* project);  // false if there are none

// Back to input/controls.json, forgetting the player's bindings
bool opx_input_reset_player_map(OPXInput* input, const OPXProject* project);

#endif // OPXIUM_INPUT_H
