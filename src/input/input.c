#include "opxium/input.h"
#include "cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char* name; int code; } NameCode;

static const NameCode NAMED_KEYS[] = {
    {"Space", GLFW_KEY_SPACE},           {"Enter", GLFW_KEY_ENTER},
    {"Escape", GLFW_KEY_ESCAPE},         {"Tab", GLFW_KEY_TAB},
    {"Backspace", GLFW_KEY_BACKSPACE},   {"Left", GLFW_KEY_LEFT},
    {"Right", GLFW_KEY_RIGHT},           {"Up", GLFW_KEY_UP},
    {"Down", GLFW_KEY_DOWN},             {"LeftShift", GLFW_KEY_LEFT_SHIFT},
    {"RightShift", GLFW_KEY_RIGHT_SHIFT},{"LeftControl", GLFW_KEY_LEFT_CONTROL},
    {"RightControl", GLFW_KEY_RIGHT_CONTROL}, {"LeftAlt", GLFW_KEY_LEFT_ALT},
    {"RightAlt", GLFW_KEY_RIGHT_ALT},
};

static const NameCode MOUSE_BUTTONS[] = {
    {"Left", GLFW_MOUSE_BUTTON_LEFT}, {"Right", GLFW_MOUSE_BUTTON_RIGHT},
    {"Middle", GLFW_MOUSE_BUTTON_MIDDLE},
};

static const NameCode GAMEPAD_BUTTONS[] = {
    {"A", GLFW_GAMEPAD_BUTTON_A},                 {"B", GLFW_GAMEPAD_BUTTON_B},
    {"X", GLFW_GAMEPAD_BUTTON_X},                 {"Y", GLFW_GAMEPAD_BUTTON_Y},
    {"LeftBumper", GLFW_GAMEPAD_BUTTON_LEFT_BUMPER},
    {"RightBumper", GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER},
    {"Back", GLFW_GAMEPAD_BUTTON_BACK},           {"Start", GLFW_GAMEPAD_BUTTON_START},
    {"DpadUp", GLFW_GAMEPAD_BUTTON_DPAD_UP},      {"DpadRight", GLFW_GAMEPAD_BUTTON_DPAD_RIGHT},
    {"DpadDown", GLFW_GAMEPAD_BUTTON_DPAD_DOWN},  {"DpadLeft", GLFW_GAMEPAD_BUTTON_DPAD_LEFT},
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))

static bool equals_nocase(const char* a, const char* b) {
    for (; *a && *b; a++, b++) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (ca != cb) return false;
    }
    return *a == *b;
}

static bool lookup(const NameCode* table, size_t count, const char* name, int* code) {
    for (size_t i = 0; i < count; i++) {
        if (equals_nocase(table[i].name, name)) { *code = table[i].code; return true; }
    }
    return false;
}

bool opx_input_parse_binding(const char* text, OPXBinding* out) {
    if (!text || !*text) return false;

    if (strncmp(text, "Mouse:", 6) == 0 || strncmp(text, "mouse:", 6) == 0) {
        out->kind = OPX_BIND_MOUSE;
        return lookup(MOUSE_BUTTONS, COUNT(MOUSE_BUTTONS), text + 6, &out->code);
    }
    if (strncmp(text, "Gamepad:", 8) == 0 || strncmp(text, "gamepad:", 8) == 0) {
        out->kind = OPX_BIND_GAMEPAD;
        return lookup(GAMEPAD_BUTTONS, COUNT(GAMEPAD_BUTTONS), text + 8, &out->code);
    }

    out->kind = OPX_BIND_KEY;
    size_t len = strlen(text);
    if (len == 1) {
        char c = text[0];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (c >= 'A' && c <= 'Z') { out->code = GLFW_KEY_A + (c - 'A'); return true; }
        if (c >= '0' && c <= '9') { out->code = GLFW_KEY_0 + (c - '0'); return true; }
        return false;
    }
    if ((text[0] == 'F' || text[0] == 'f') && len <= 3) {
        char* end;
        long n = strtol(text + 1, &end, 10);
        if (*end == '\0' && n >= 1 && n <= 12) { out->code = GLFW_KEY_F1 + (int)(n - 1); return true; }
    }
    return lookup(NAMED_KEYS, COUNT(NAMED_KEYS), text, &out->code);
}

void opx_input_init(OPXInput* input, GLFWwindow* window) {
    memset(input, 0, sizeof(*input));
    input->window = window;
}

static void add_binding(OPXAction* action, const char* text) {
    OPXBinding binding;
    if (!opx_input_parse_binding(text, &binding)) {
        fprintf(stderr, "[Opxium Input] Unknown binding '%s' for action '%s'\n", text, action->name);
        return;
    }
    if (action->bindingCount >= OPX_MAX_BINDINGS) {
        fprintf(stderr, "[Opxium Input] Action '%s' has more than %d bindings\n", action->name, OPX_MAX_BINDINGS);
        return;
    }
    action->bindings[action->bindingCount++] = binding;
}

bool opx_input_parse_map(OPXInput* input, const char* json) {
    cJSON* root = cJSON_Parse(json);
    if (!root) {
        fprintf(stderr, "[Opxium Input] controls file is not valid JSON\n");
        return false;
    }
    const cJSON* actions = cJSON_GetObjectItemCaseSensitive(root, "actions");
    if (!cJSON_IsObject(actions)) {
        fprintf(stderr, "[Opxium Input] controls file needs an \"actions\" object\n");
        cJSON_Delete(root);
        return false;
    }

    input->actionCount = 0;
    const cJSON* entry;
    cJSON_ArrayForEach(entry, actions) {
        if (input->actionCount >= OPX_MAX_ACTIONS) {
            fprintf(stderr, "[Opxium Input] More than %d actions; ignoring the rest\n", OPX_MAX_ACTIONS);
            break;
        }
        OPXAction* action = &input->actions[input->actionCount++];
        memset(action, 0, sizeof(*action));
        snprintf(action->name, sizeof(action->name), "%s", entry->string);

        if (cJSON_IsString(entry)) {
            add_binding(action, entry->valuestring);
        } else if (cJSON_IsArray(entry)) {
            const cJSON* item;
            cJSON_ArrayForEach(item, entry) {
                if (cJSON_IsString(item)) add_binding(action, item->valuestring);
            }
        }
    }

    cJSON_Delete(root);
    return true;
}

bool opx_input_load_map(OPXInput* input, const OPXProject* project, const char* file) {
    char* text = opx_project_read_file(project, OPX_DIR_INPUT, file, NULL);
    if (!text) {
        fprintf(stderr, "[Opxium Input] input/%s not found; no actions bound\n", file);
        return false;
    }
    bool ok = opx_input_parse_map(input, text);
    free(text);
    if (ok) printf("[Opxium Input] Loaded %d action(s) from input/%s\n", input->actionCount, file);
    return ok;
}

static bool binding_active(const OPXInput* input, const OPXBinding* b, const GLFWgamepadstate* pad,
                           bool hasPad) {
    if (!input->window) return false;
    switch (b->kind) {
    case OPX_BIND_KEY:     return glfwGetKey(input->window, b->code) == GLFW_PRESS;
    case OPX_BIND_MOUSE:   return glfwGetMouseButton(input->window, b->code) == GLFW_PRESS;
    case OPX_BIND_GAMEPAD: return hasPad && pad->buttons[b->code] == GLFW_PRESS;
    }
    return false;
}

void opx_input_update(OPXInput* input) {
    GLFWgamepadstate pad = {{0}, {0}};
    bool hasPad = false;
    for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST && !hasPad; jid++) {
        hasPad = glfwJoystickIsGamepad(jid) && glfwGetGamepadState(jid, &pad);
    }

    for (int i = 0; i < input->actionCount; i++) {
        OPXAction* a = &input->actions[i];
        a->wasDown = a->down;
        a->down = false;
        for (int b = 0; b < a->bindingCount && !a->down; b++)
            a->down = binding_active(input, &a->bindings[b], &pad, hasPad);
    }
}

static const OPXAction* find_action(const OPXInput* input, const char* name) {
    for (int i = 0; i < input->actionCount; i++) {
        if (strcmp(input->actions[i].name, name) == 0) return &input->actions[i];
    }
    return NULL;
}

bool opx_action_down(const OPXInput* input, const char* action) {
    const OPXAction* a = find_action(input, action);
    return a && a->down;
}

bool opx_action_pressed(const OPXInput* input, const char* action) {
    const OPXAction* a = find_action(input, action);
    return a && a->down && !a->wasDown;
}

bool opx_action_released(const OPXInput* input, const char* action) {
    const OPXAction* a = find_action(input, action);
    return a && !a->down && a->wasDown;
}
