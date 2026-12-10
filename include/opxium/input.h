#ifndef OPXIUM_INPUT_H
#define OPXIUM_INPUT_H

#include "project.h"

#define OPX_MAX_ACTIONS  64
#define OPX_MAX_BINDINGS 8

typedef enum {
    OPX_BIND_KEY,
    OPX_BIND_MOUSE,
    OPX_BIND_GAMEPAD,
} OPXBindKind;

typedef struct {
    OPXBindKind kind;
    int         code; // GLFW key, mouse button or gamepad button
} OPXBinding;

typedef struct {
    char       name[32];
    OPXBinding bindings[OPX_MAX_BINDINGS];
    int        bindingCount;
    bool       down;
    bool       wasDown;
} OPXAction;

// Named actions mapped to physical inputs by input/controls.json
typedef struct {
    GLFWwindow* window;
    OPXAction   actions[OPX_MAX_ACTIONS];
    int         actionCount;
} OPXInput;

void opx_input_init(OPXInput* input, GLFWwindow* window);

// Loads <project>/input/<file>. Returns false if missing or invalid (no actions are bound).
bool opx_input_load_map(OPXInput* input, const OPXProject* project, const char* file);

// Parses an action map from a JSON string (see docs/input.md for the format).
bool opx_input_parse_map(OPXInput* input, const char* json);

// Parses one binding name: "Space", "A", "F5", "Mouse:Left", "Gamepad:A" (case-insensitive).
bool opx_input_parse_binding(const char* text, OPXBinding* out);

// Call once per frame after polling window events
void opx_input_update(OPXInput* input);

bool opx_action_down(const OPXInput* input, const char* action);     // held
bool opx_action_pressed(const OPXInput* input, const char* action);  // went down this frame
bool opx_action_released(const OPXInput* input, const char* action); // went up this frame

#endif // OPXIUM_INPUT_H
