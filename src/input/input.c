#include "opxium/input.h"
#include "../core/save_file.h"
#include "cJSON.h"
#include <math.h>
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
    {"Insert", GLFW_KEY_INSERT},         {"Delete", GLFW_KEY_DELETE},
    {"Home", GLFW_KEY_HOME},             {"End", GLFW_KEY_END},
    {"PageUp", GLFW_KEY_PAGE_UP},        {"PageDown", GLFW_KEY_PAGE_DOWN},
    {"CapsLock", GLFW_KEY_CAPS_LOCK},
    {"Minus", GLFW_KEY_MINUS},           {"Equal", GLFW_KEY_EQUAL},
    {"Comma", GLFW_KEY_COMMA},           {"Period", GLFW_KEY_PERIOD},
    {"Slash", GLFW_KEY_SLASH},           {"Backslash", GLFW_KEY_BACKSLASH},
    {"Semicolon", GLFW_KEY_SEMICOLON},   {"Apostrophe", GLFW_KEY_APOSTROPHE},
    {"LeftBracket", GLFW_KEY_LEFT_BRACKET}, {"RightBracket", GLFW_KEY_RIGHT_BRACKET},
    {"Grave", GLFW_KEY_GRAVE_ACCENT},
    {"Keypad0", GLFW_KEY_KP_0}, {"Keypad1", GLFW_KEY_KP_1}, {"Keypad2", GLFW_KEY_KP_2},
    {"Keypad3", GLFW_KEY_KP_3}, {"Keypad4", GLFW_KEY_KP_4}, {"Keypad5", GLFW_KEY_KP_5},
    {"Keypad6", GLFW_KEY_KP_6}, {"Keypad7", GLFW_KEY_KP_7}, {"Keypad8", GLFW_KEY_KP_8},
    {"Keypad9", GLFW_KEY_KP_9}, {"KeypadEnter", GLFW_KEY_KP_ENTER},
};

static const NameCode MOUSE_BUTTONS[] = {
    {"Left", GLFW_MOUSE_BUTTON_LEFT}, {"Right", GLFW_MOUSE_BUTTON_RIGHT},
    {"Middle", GLFW_MOUSE_BUTTON_MIDDLE}, {"Button4", GLFW_MOUSE_BUTTON_4}, {"Button5", GLFW_MOUSE_BUTTON_5},
};

static const NameCode GAMEPAD_BUTTONS[] = {
    {"A", GLFW_GAMEPAD_BUTTON_A},                 {"B", GLFW_GAMEPAD_BUTTON_B},
    {"X", GLFW_GAMEPAD_BUTTON_X},                 {"Y", GLFW_GAMEPAD_BUTTON_Y},
    {"LeftBumper", GLFW_GAMEPAD_BUTTON_LEFT_BUMPER},
    {"RightBumper", GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER},
    {"Back", GLFW_GAMEPAD_BUTTON_BACK},           {"Start", GLFW_GAMEPAD_BUTTON_START},
    {"DpadUp", GLFW_GAMEPAD_BUTTON_DPAD_UP},      {"DpadRight", GLFW_GAMEPAD_BUTTON_DPAD_RIGHT},
    {"DpadDown", GLFW_GAMEPAD_BUTTON_DPAD_DOWN},  {"DpadLeft", GLFW_GAMEPAD_BUTTON_DPAD_LEFT},
    {"LeftThumb", GLFW_GAMEPAD_BUTTON_LEFT_THUMB}, {"RightThumb", GLFW_GAMEPAD_BUTTON_RIGHT_THUMB},
    {"Guide", GLFW_GAMEPAD_BUTTON_GUIDE},
};

static const NameCode GAMEPAD_AXES[] = {
    {"LeftX", GLFW_GAMEPAD_AXIS_LEFT_X},   {"LeftY", GLFW_GAMEPAD_AXIS_LEFT_Y},
    {"RightX", GLFW_GAMEPAD_AXIS_RIGHT_X}, {"RightY", GLFW_GAMEPAD_AXIS_RIGHT_Y},
    {"LeftTrigger", GLFW_GAMEPAD_AXIS_LEFT_TRIGGER},
    {"RightTrigger", GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER},
};

#define PUSH_THRESHOLD   0.5f    // how far a stick or trigger must go to count as a button press
#define DEFAULT_DEADZONE 0.15f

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

static const char* name_of(const NameCode* table, size_t count, int code) {
    for (size_t i = 0; i < count; i++)
        if (table[i].code == code) return table[i].name;
    return NULL;
}

static bool has_prefix(const char* text, const char* prefix) {
    char start[16];
    snprintf(start, sizeof(start), "%.*s", (int)strlen(prefix), text);
    return equals_nocase(start, prefix);
}

static bool is_trigger(int axis) {
    return axis == GLFW_GAMEPAD_AXIS_LEFT_TRIGGER || axis == GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER;
}

// "LeftX", "LeftX+", "RightTrigger"
static bool parse_gamepad_axis(const char* text, OPXBinding* out) {
    char name[24];
    size_t len = strlen(text);
    if (len == 0 || len >= sizeof(name)) return false;
    memcpy(name, text, len + 1);

    out->kind = OPX_BIND_GAMEPAD_AXIS;
    out->sign = 0;
    if (name[len - 1] == '+' || name[len - 1] == '-') {
        out->sign = name[len - 1] == '+' ? 1 : -1;
        name[len - 1] = '\0';
    }
    if (!lookup(GAMEPAD_AXES, COUNT(GAMEPAD_AXES), name, &out->code)) return false;
    return !(is_trigger(out->code) && out->sign != 0);   // a trigger only goes one way
}

bool opx_input_parse_binding(const char* text, OPXBinding* out) {
    if (!text || !*text) return false;
    out->code = 0;
    out->sign = 0;

    if (has_prefix(text, "Mouse:")) {
        out->kind = OPX_BIND_MOUSE;
        return lookup(MOUSE_BUTTONS, COUNT(MOUSE_BUTTONS), text + 6, &out->code);
    }
    if (has_prefix(text, "Gamepad:")) {
        out->kind = OPX_BIND_GAMEPAD;
        return lookup(GAMEPAD_BUTTONS, COUNT(GAMEPAD_BUTTONS), text + 8, &out->code) ||
               parse_gamepad_axis(text + 8, out);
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

void opx_input_binding_name(const OPXBinding* b, char* out, size_t capacity) {
    const char* name = NULL;
    switch (b->kind) {
    case OPX_BIND_KEY:
        if ((b->code >= GLFW_KEY_A && b->code <= GLFW_KEY_Z) || (b->code >= GLFW_KEY_0 && b->code <= GLFW_KEY_9)) {
            snprintf(out, capacity, "%c", (char)b->code);   // GLFW uses the letters' own codes
            return;
        }
        if (b->code >= GLFW_KEY_F1 && b->code <= GLFW_KEY_F12) {
            snprintf(out, capacity, "F%d", b->code - GLFW_KEY_F1 + 1);
            return;
        }
        name = name_of(NAMED_KEYS, COUNT(NAMED_KEYS), b->code);
        snprintf(out, capacity, "%s", name ? name : "?");
        return;
    case OPX_BIND_MOUSE:
        name = name_of(MOUSE_BUTTONS, COUNT(MOUSE_BUTTONS), b->code);
        snprintf(out, capacity, "Mouse:%s", name ? name : "?");
        return;
    case OPX_BIND_GAMEPAD:
        name = name_of(GAMEPAD_BUTTONS, COUNT(GAMEPAD_BUTTONS), b->code);
        snprintf(out, capacity, "Gamepad:%s", name ? name : "?");
        return;
    case OPX_BIND_GAMEPAD_AXIS:
        name = name_of(GAMEPAD_AXES, COUNT(GAMEPAD_AXES), b->code);
        snprintf(out, capacity, "Gamepad:%s%s", name ? name : "?", b->sign > 0 ? "+" : (b->sign < 0 ? "-" : ""));
        return;
    case OPX_BIND_ACTION: break;
    }
    snprintf(out, capacity, "?");
}

void opx_input_init(OPXInput* input, GLFWwindow* window) {
    memset(input, 0, sizeof(*input));
    input->window = window;
    input->deadzone = DEFAULT_DEADZONE;
}

static void add_binding(OPXAction* action, const char* text) {
    OPXBinding binding;
    if (!opx_input_parse_binding(text, &binding)) {
        fprintf(stderr, "[Opxium Input] Unknown binding '%s' for action '%s'\n", text, action->name);
        return;
    }
    if (binding.kind == OPX_BIND_GAMEPAD_AXIS && binding.sign == 0 && !is_trigger(binding.code)) {
        fprintf(stderr, "[Opxium Input] Action '%s': '%s' is a whole stick; write '%s+' or '%s-', or put it under \"axes\"\n",
                action->name, text, text, text);
        return;
    }
    if (action->bindingCount >= OPX_MAX_BINDINGS) {
        fprintf(stderr, "[Opxium Input] Action '%s' has more than %d bindings\n", action->name, OPX_MAX_BINDINGS);
        return;
    }
    action->bindings[action->bindingCount++] = binding;
}

static void read_bindings(OPXAction* action, const cJSON* entry) {
    action->bindingCount = 0;
    if (cJSON_IsString(entry)) {
        add_binding(action, entry->valuestring);
    } else if (cJSON_IsArray(entry)) {
        const cJSON* item;
        cJSON_ArrayForEach(item, entry) {
            if (cJSON_IsString(item)) add_binding(action, item->valuestring);
        }
    }
}

// One half of an axis pair: a normal binding, or "Action:<name>"
static bool parse_pair_half(const OPXInput* input, const char* text, OPXBinding* out) {
    if (!has_prefix(text, "Action:")) return opx_input_parse_binding(text, out);
    for (int i = 0; i < input->actionCount; i++) {
        if (strcmp(input->actions[i].name, text + 7) != 0) continue;
        *out = (OPXBinding){OPX_BIND_ACTION, i, 0};
        return true;
    }
    return false;
}

// "Gamepad:LeftX" or a pair such as ["A", "D"] or ["Action:left", "Action:right"]
static void add_axis_binding(const OPXInput* input, OPXAxis* axis, const cJSON* item) {
    OPXAxisBinding b = {0};
    bool ok;
    if (cJSON_IsArray(item)) {
        const cJSON* neg = cJSON_GetArrayItem(item, 0);
        const cJSON* pos = cJSON_GetArrayItem(item, 1);
        b.isPair = true;
        ok = cJSON_GetArraySize(item) == 2 && cJSON_IsString(neg) && cJSON_IsString(pos) &&
             parse_pair_half(input, neg->valuestring, &b.negative) &&
             parse_pair_half(input, pos->valuestring, &b.positive);
    } else {
        ok = cJSON_IsString(item) && opx_input_parse_binding(item->valuestring, &b.positive) &&
             b.positive.kind == OPX_BIND_GAMEPAD_AXIS;
    }
    if (!ok) {
        fprintf(stderr, "[Opxium Input] Axis '%s': each entry must be a stick (\"Gamepad:LeftX\"), a trigger, "
                        "or a pair ([\"A\", \"D\"] or [\"Action:left\", \"Action:right\"])\n", axis->name);
        return;
    }
    if (axis->bindingCount >= OPX_MAX_BINDINGS) {
        fprintf(stderr, "[Opxium Input] Axis '%s' has more than %d bindings\n", axis->name, OPX_MAX_BINDINGS);
        return;
    }
    axis->bindings[axis->bindingCount++] = b;
}

static void copy_name(char* out, const char* name) {
    if (strlen(name) >= OPX_ACTION_NAME_MAX)
        fprintf(stderr, "[Opxium Input] Name '%s' is longer than %d characters\n", name, OPX_ACTION_NAME_MAX - 1);
    snprintf(out, OPX_ACTION_NAME_MAX, "%s", name);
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

    input->rebind = OPX_REBIND_NONE;   // it would point at an action that may be gone
    input->actionCount = 0;
    const cJSON* entry;
    cJSON_ArrayForEach(entry, actions) {
        if (input->actionCount >= OPX_MAX_ACTIONS) {
            fprintf(stderr, "[Opxium Input] More than %d actions; ignoring the rest\n", OPX_MAX_ACTIONS);
            break;
        }
        OPXAction* action = &input->actions[input->actionCount++];
        memset(action, 0, sizeof(*action));
        copy_name(action->name, entry->string);
        read_bindings(action, entry);
    }

    input->axisCount = 0;
    const cJSON* axes = cJSON_GetObjectItemCaseSensitive(root, "axes");
    cJSON_ArrayForEach(entry, axes) {
        if (!entry->string) break;     // "axes" is a list instead of an object
        if (input->axisCount >= OPX_MAX_AXES) {
            fprintf(stderr, "[Opxium Input] More than %d axes; ignoring the rest\n", OPX_MAX_AXES);
            break;
        }
        OPXAxis* axis = &input->axes[input->axisCount++];
        memset(axis, 0, sizeof(*axis));
        copy_name(axis->name, entry->string);
        if (cJSON_IsArray(entry)) {
            const cJSON* item;
            cJSON_ArrayForEach(item, entry) add_axis_binding(input, axis, item);
        } else {
            add_axis_binding(input, axis, entry);
        }
    }

    const cJSON* deadzone = cJSON_GetObjectItemCaseSensitive(root, "deadzone");
    input->deadzone = DEFAULT_DEADZONE;
    if (cJSON_IsNumber(deadzone) && deadzone->valuedouble >= 0.0 && deadzone->valuedouble < 1.0)
        input->deadzone = (float)deadzone->valuedouble;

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
    if (ok) printf("[Opxium Input] Loaded %d action(s) and %d axis(es) from input/%s\n", input->actionCount, input->axisCount, file);
    return ok;
}

// ── Every frame ───────────────────────────────────────────────────────────────

// How far a stick or trigger is pushed, ignoring the small wobble around the middle. Starts from
// 0 at the edge of the dead zone so movement does not begin with a jump.
static float pad_axis(const OPXRawInput* raw, int axis, float deadzone) {
    if (!raw->hasPad) return 0.0f;
    float v = raw->padAxes[axis], size = fabsf(v);
    if (size <= deadzone) return 0.0f;
    size = fminf((size - deadzone) / (1.0f - deadzone), 1.0f);
    return v < 0.0f ? -size : size;
}

static bool binding_active(const OPXRawInput* raw, const OPXBinding* b) {
    switch (b->kind) {
    case OPX_BIND_KEY:     return raw->keys[b->code];
    case OPX_BIND_MOUSE:   return raw->mouse[b->code];
    case OPX_BIND_GAMEPAD: return raw->hasPad && raw->padButtons[b->code];
    case OPX_BIND_GAMEPAD_AXIS:
        return raw->hasPad && (b->sign < 0 ? -raw->padAxes[b->code] : raw->padAxes[b->code]) > PUSH_THRESHOLD;
    case OPX_BIND_ACTION: return false;   // see pair_half_active
    }
    return false;
}

static bool pair_half_active(const OPXInput* input, const OPXRawInput* raw, const OPXBinding* b) {
    return b->kind == OPX_BIND_ACTION ? input->actions[b->code].down : binding_active(raw, b);
}

static float axis_value(const OPXInput* input, const OPXRawInput* raw, const OPXAxis* axis) {
    float best = 0.0f;   // whichever device is pushed furthest wins
    for (int i = 0; i < axis->bindingCount; i++) {
        const OPXAxisBinding* b = &axis->bindings[i];
        float v;
        if (b->isPair) {
            v = (float)pair_half_active(input, raw, &b->positive) - (float)pair_half_active(input, raw, &b->negative);
        } else {
            v = pad_axis(raw, b->positive.code, input->deadzone);
            if (b->positive.sign < 0) v = -v;   // "LeftY-" is the stick the other way up
        }
        if (fabsf(v) > fabsf(best)) best = v;
    }
    return best;
}

// The first thing being pressed, if any
static bool anything_pressed(const OPXRawInput* raw, OPXBinding* out) {
    OPXBinding b = {OPX_BIND_KEY, 0, 0};
    for (b.code = 0; b.code <= GLFW_KEY_LAST; b.code++)
        if (raw->keys[b.code]) { *out = b; return true; }
    b.kind = OPX_BIND_MOUSE;
    for (b.code = 0; b.code <= GLFW_MOUSE_BUTTON_LAST; b.code++)
        if (raw->mouse[b.code]) { *out = b; return true; }
    if (!raw->hasPad) return false;
    b.kind = OPX_BIND_GAMEPAD;
    for (b.code = 0; b.code <= GLFW_GAMEPAD_BUTTON_LAST; b.code++)
        if (raw->padButtons[b.code]) { *out = b; return true; }
    b.kind = OPX_BIND_GAMEPAD_AXIS;
    for (b.code = 0; b.code <= GLFW_GAMEPAD_AXIS_LAST; b.code++) {
        if (fabsf(raw->padAxes[b.code]) <= PUSH_THRESHOLD) continue;
        b.sign = is_trigger(b.code) ? 0 : (raw->padAxes[b.code] > 0.0f ? 1 : -1);
        *out = b;
        return true;
    }
    return false;
}

static void listen_for_rebind(OPXInput* input, const OPXRawInput* raw) {
    OPXBinding pressed;
    if (!anything_pressed(raw, &pressed)) return;
    input->waitForRelease = true;   // the press that chose the binding must not also trigger it
    if (pressed.kind == OPX_BIND_KEY && pressed.code == GLFW_KEY_ESCAPE) {
        input->rebind = OPX_REBIND_CANCELLED;
        return;
    }
    char name[32];
    OPXBinding check;
    opx_input_binding_name(&pressed, name, sizeof(name));
    if (!opx_input_parse_binding(name, &check)) return;   // a key without a name could not be saved

    OPXAction* action = &input->actions[input->rebindAction];
    if (input->rebindSlot >= action->bindingCount) input->rebindSlot = action->bindingCount++;
    action->bindings[input->rebindSlot] = pressed;
    input->rebind = OPX_REBIND_DONE;
}

static void append_utf8(char* text, size_t capacity, uint32_t c) {
    char bytes[5] = {0};
    if (c < 0x80) {
        bytes[0] = (char)c;
    } else if (c < 0x800) {
        bytes[0] = (char)(0xC0 | (c >> 6));
        bytes[1] = (char)(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
        bytes[0] = (char)(0xE0 | (c >> 12));
        bytes[1] = (char)(0x80 | ((c >> 6) & 0x3F));
        bytes[2] = (char)(0x80 | (c & 0x3F));
    } else {
        bytes[0] = (char)(0xF0 | ((c >> 18) & 0x07));
        bytes[1] = (char)(0x80 | ((c >> 12) & 0x3F));
        bytes[2] = (char)(0x80 | ((c >> 6) & 0x3F));
        bytes[3] = (char)(0x80 | (c & 0x3F));
    }
    size_t used = strlen(text), extra = strlen(bytes);
    if (used + extra < capacity) memcpy(text + used, bytes, extra + 1);
}

static void type_into(OPXInput* input, const OPXRawInput* raw) {
    OPXTextField* field = input->textField;
    for (int i = 0; i < raw->typedCount && field->state == OPX_TEXT_EDITING; i++) {
        uint32_t c = raw->typed[i];
        if (c == 8) {
            size_t len = strlen(field->text);
            if (len) len--;
            while (len && ((unsigned char)field->text[len] & 0xC0) == 0x80) len--;   // whole character
            field->text[len] = '\0';
        } else if (c == 13) {
            field->state = OPX_TEXT_SUBMITTED;
        } else if (c == 27) {
            field->state = OPX_TEXT_CANCELLED;
        } else if (c >= 32 && c != 127) {
            append_utf8(field->text, sizeof(field->text), c);
        }
    }
    if (field->state != OPX_TEXT_EDITING) opx_input_text_end(input);
}

// Which device is in the player's hands
static OPXInputDevice device_used(const OPXInput* input, const OPXRawInput* raw) {
    OPXBinding b;
    if (anything_pressed(raw, &b)) return b.kind == OPX_BIND_GAMEPAD || b.kind == OPX_BIND_GAMEPAD_AXIS ? OPX_DEVICE_GAMEPAD : OPX_DEVICE_KEYBOARD;
    const float dx = raw->mousePosition.x - input->mouse.x, dy = raw->mousePosition.y - input->mouse.y;
    return dx * dx + dy * dy > 9.0f ? OPX_DEVICE_KEYBOARD : input->device;
}

void opx_input_update_from(OPXInput* input, const OPXRawInput* raw) {
    input->device = device_used(input, raw);
    input->mouse  = raw->mousePosition;
    input->scroll = raw->scroll;
    input->time   = raw->time;

    bool idle = true;   // while typing or rebinding the game sees nothing pressed
    OPXBinding ignored;
    if (input->waitForRelease && anything_pressed(raw, &ignored)) {
        if (input->textField) type_into(input, raw);
    } else {
        input->waitForRelease = false;
        if (input->rebind == OPX_REBIND_WAITING) listen_for_rebind(input, raw);
        else if (input->textField) type_into(input, raw);
        else idle = false;
    }

    for (int i = 0; i < input->actionCount; i++) {
        OPXAction* a = &input->actions[i];
        a->wasDown = a->down;
        a->down = false;
        for (int b = 0; b < a->bindingCount && !a->down && !idle; b++)
            a->down = binding_active(raw, &a->bindings[b]);
        if (input->tapToHold && a->held && !idle) {   // a tap begins it, the next ends it
            if (a->down && !a->touched) a->latched = !a->latched;
            a->touched = a->down;
            a->down    = a->latched;
        } else a->latched = a->touched = false;
        if (a->down && !a->wasDown) { a->waiting = true; a->pressedAt = input->time; }
    }
    for (int i = 0; i < input->axisCount; i++)
        input->axes[i].value = idle ? 0.0f : axis_value(input, raw, &input->axes[i]);
}

// Says which gamepad is used, or why one is not
static void report_pad(int used) {
    static int  last = -1;
    static bool told[GLFW_JOYSTICK_LAST + 1];
    if (used != last) {
        if (used >= 0) printf("[Opxium Input] Using gamepad: %s\n", glfwGetGamepadName(used));
        else printf("[Opxium Input] The gamepad is gone\n");
        last = used;
    }
    for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; jid++) {
        bool strange = glfwJoystickPresent(jid) && !glfwJoystickIsGamepad(jid);
        if (strange && !told[jid])
            fprintf(stderr, "[Opxium Input] '%s' is connected, but which button is which is not known, so it is not used. Its id is %s\n",
                    glfwGetJoystickName(jid), glfwGetJoystickGUID(jid));
        told[jid] = strange;
    }
}

void opx_input_read(OPXInput* input, OPXRawInput* out) {
    OPXRawInput raw;
    memset(&raw, 0, sizeof(raw));   // also what lies between the fields: a recording keeps only what changes
    if (input->window) {
        for (int k = GLFW_KEY_SPACE; k <= GLFW_KEY_LAST; k++) raw.keys[k] = glfwGetKey(input->window, k) == GLFW_PRESS;
        for (int b = 0; b <= GLFW_MOUSE_BUTTON_LAST; b++) raw.mouse[b] = glfwGetMouseButton(input->window, b) == GLFW_PRESS;

        GLFWgamepadstate pad;
        int used = -1;
        for (int jid = GLFW_JOYSTICK_1, found = 0; jid <= GLFW_JOYSTICK_LAST && found <= OPX_MORE_PADS; jid++) {
            if (!glfwJoystickIsGamepad(jid) || !glfwGetGamepadState(jid, &pad)) continue;
            const int more = found++ - 1;
            bool* buttons = more < 0 ? raw.padButtons : raw.morePads[more].buttons;
            float* axes = more < 0 ? raw.padAxes : raw.morePads[more].axes;
            if (more < 0) { raw.hasPad = true; used = jid; }
            else raw.morePads[more].has = true;
            for (int i = 0; i <= GLFW_GAMEPAD_BUTTON_LAST; i++) buttons[i] = pad.buttons[i] == GLFW_PRESS;
            for (int i = 0; i <= GLFW_GAMEPAD_AXIS_LAST; i++)
                axes[i] = is_trigger(i) ? (pad.axes[i] + 1.0f) * 0.5f : pad.axes[i];   // GLFW rests triggers at -1
        }
        report_pad(used);

        double x, y;
        glfwGetCursorPos(input->window, &x, &y);
        raw.mousePosition = vec2((float)x, (float)y);

        OpxiumWindow* window = glfwGetWindowUserPointer(input->window);
        if (window) {
            raw.scroll = window->scroll;
            raw.typedCount = window->typedCount;
            memcpy(raw.typed, window->typed, sizeof(raw.typed));
            window->scroll = 0.0f;
            window->typedCount = 0;
        }
    }
    raw.time = glfwGetTime();
    memcpy(out, &raw, sizeof(raw));
}

void opx_input_update(OPXInput* input) {
    OPXRawInput raw;
    opx_input_read(input, &raw);
    opx_input_update_from(input, &raw);
}

int opx_input_pads(const OPXRawInput* raw) {
    int n = raw->hasPad;
    for (int i = 0; i < OPX_MORE_PADS; i++) n += raw->morePads[i].has;
    return n;
}

void opx_input_update_device(OPXInput* input, const OPXRawInput* raw, int pad) {
    OPXRawInput own = *raw;
    if (pad != 0) {
        own.hasPad = false;
        memset(own.padButtons, 0, sizeof(own.padButtons));
        memset(own.padAxes, 0, sizeof(own.padAxes));
    }
    if (pad > 0 && pad <= OPX_MORE_PADS && raw->morePads[pad - 1].has) {
        own.hasPad = true;
        memcpy(own.padButtons, raw->morePads[pad - 1].buttons, sizeof(own.padButtons));
        memcpy(own.padAxes, raw->morePads[pad - 1].axes, sizeof(own.padAxes));
    }
    if (pad >= 0) {
        memset(own.keys, 0, sizeof(own.keys));
        memset(own.mouse, 0, sizeof(own.mouse));
        own.scroll = 0;
        own.typedCount = 0;
    }
    opx_input_update_from(input, &own);
}

// ── Reading ───────────────────────────────────────────────────────────────────

// A misspelt name would otherwise just never do anything, which is hard to track down
static void warn_unknown(const char* kind, const char* name) {
    static char warned[16][OPX_ACTION_NAME_MAX];
    static int  count;
    for (int i = 0; i < count; i++)
        if (strncmp(warned[i], name, OPX_ACTION_NAME_MAX - 1) == 0) return;
    if (count >= 16) return;
    snprintf(warned[count++], OPX_ACTION_NAME_MAX, "%s", name);
    fprintf(stderr, "[Opxium Input] No %s called '%s' in input/controls.json\n", kind, name);
}

static const OPXAction* find_action(const OPXInput* input, const char* name) {
    for (int i = 0; i < input->actionCount; i++) {
        if (strcmp(input->actions[i].name, name) == 0) return &input->actions[i];
    }
    warn_unknown("action", name);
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

bool opx_action_buffered(const OPXInput* input, const char* action, float seconds) {
    const OPXAction* a = find_action(input, action);
    return a && a->waiting && input->time - a->pressedAt <= (double)seconds;
}

void opx_action_use(OPXInput* input, const char* action) {
    const OPXAction* a = find_action(input, action);
    if (a) input->actions[a - input->actions].waiting = false;
}

float opx_axis(const OPXInput* input, const char* axis) {
    for (int i = 0; i < input->axisCount; i++)
        if (strcmp(input->axes[i].name, axis) == 0) return input->axes[i].value;
    warn_unknown("axis", axis);
    return 0.0f;
}

Vec2 opx_axis2(const OPXInput* input, const char* xAxis, const char* yAxis) {
    Vec2 v = vec2(opx_axis(input, xAxis), opx_axis(input, yAxis));
    return vec2_len(v) > 1.0f ? vec2_norm(v) : v;
}

// ── Typing ────────────────────────────────────────────────────────────────────

void opx_input_text_begin(OPXInput* input, OPXTextField* field) {
    field->state = OPX_TEXT_EDITING;
    field->text[sizeof(field->text) - 1] = '\0';
    input->textField = field;
}

void opx_input_text_end(OPXInput* input) {
    if (!input->textField) return;
    input->textField = NULL;
    input->waitForRelease = true;   // so the Enter or Escape that ended it does not reach the game
}

// ── Rebinding ─────────────────────────────────────────────────────────────────

bool opx_input_rebind(OPXInput* input, const char* action, int slot) {
    for (int i = 0; i < input->actionCount; i++) {
        if (strcmp(input->actions[i].name, action) != 0) continue;
        if (slot < 0 || slot >= OPX_MAX_BINDINGS) return false;
        input->rebindAction   = i;
        input->rebindSlot     = slot;
        input->rebind         = OPX_REBIND_WAITING;
        input->waitForRelease = true;   // the click that asked for this is still held
        return true;
    }
    warn_unknown("action", action);
    return false;
}

OPXRebindState opx_input_rebind_state(OPXInput* input) {
    OPXRebindState state = input->rebind;
    if (state != OPX_REBIND_WAITING) input->rebind = OPX_REBIND_NONE;
    return state;
}

const char* opx_input_binding_user(const OPXInput* input, const OPXBinding* binding, const char* exceptAction) {
    for (int i = 0; i < input->actionCount; i++) {
        const OPXAction* a = &input->actions[i];
        if (exceptAction && strcmp(a->name, exceptAction) == 0) continue;
        for (int b = 0; b < a->bindingCount; b++)
            if (a->bindings[b].kind == binding->kind && a->bindings[b].code == binding->code &&
                a->bindings[b].sign == binding->sign) return a->name;
    }
    return NULL;
}

#define PLAYER_MAP "_controls"

bool opx_input_save_player_map(const OPXInput* input, const OPXProject* project) {
    cJSON* root = cJSON_CreateObject();
    cJSON* actions = cJSON_AddObjectToObject(root, "actions");
    for (int i = 0; actions && i < input->actionCount; i++) {
        cJSON* list = cJSON_AddArrayToObject(actions, input->actions[i].name);
        for (int b = 0; list && b < input->actions[i].bindingCount; b++) {
            char name[32];
            opx_input_binding_name(&input->actions[i].bindings[b], name, sizeof(name));
            cJSON_AddItemToArray(list, cJSON_CreateString(name));
        }
    }
    bool ok = actions && opx_save_file_write(project, PLAYER_MAP, root);
    cJSON_Delete(root);
    return ok;
}

bool opx_input_load_player_map(OPXInput* input, const OPXProject* project) {
    if (!opx_save_file_exists(project, PLAYER_MAP)) return false;
    cJSON* root = opx_save_file_read(project, PLAYER_MAP);
    if (!root) {
        fprintf(stderr, "[Opxium Input] The player's saved controls are damaged; using input/controls.json\n");
        return false;
    }
    // Only actions the game still has: an update may have added or removed some since
    const cJSON* actions = cJSON_GetObjectItemCaseSensitive(root, "actions");
    for (int i = 0; i < input->actionCount; i++) {
        const cJSON* entry = cJSON_GetObjectItemCaseSensitive(actions, input->actions[i].name);
        if (cJSON_IsArray(entry)) read_bindings(&input->actions[i], entry);
    }
    cJSON_Delete(root);
    printf("[Opxium Input] Loaded the player's own controls\n");
    return true;
}

bool opx_input_reset_player_map(OPXInput* input, const OPXProject* project) {
    bool gone = opx_save_file_delete(project, PLAYER_MAP);
    return opx_input_load_map(input, project, "controls.json") && gone;
}

// ── Showing what to press ─────────────────────────────────────────────────────

static void short_name(const char* name, char* out, size_t capacity) {
    static const char* const SHORT[][2] = {
        {"LeftShift", "Shift"}, {"RightShift", "Shift"}, {"LeftControl", "Ctrl"}, {"RightControl", "Ctrl"}, {"LeftAlt", "Alt"}, {"RightAlt", "Alt"},
        {"Escape", "Esc"}, {"Minus", "-"}, {"Equal", "="}, {"Comma", ","}, {"Period", "."}, {"Slash", "/"}, {"Backslash", "\\"}, {"Semicolon", ";"},
        {"Apostrophe", "'"}, {"LeftBracket", "["}, {"RightBracket", "]"}, {"Grave", "`"}, {"PageUp", "Page up"}, {"PageDown", "Page down"},
        {"Mouse:Left", "Left click"}, {"Mouse:Right", "Right click"}, {"Mouse:Middle", "Wheel click"},
        {"Gamepad:LeftBumper", "LB"}, {"Gamepad:RightBumper", "RB"}, {"Gamepad:LeftTrigger", "LT"}, {"Gamepad:RightTrigger", "RT"},
        {"Gamepad:LeftThumb", "L3"}, {"Gamepad:RightThumb", "R3"},
        {"Gamepad:DpadUp", "D-pad up"}, {"Gamepad:DpadDown", "D-pad down"}, {"Gamepad:DpadLeft", "D-pad left"}, {"Gamepad:DpadRight", "D-pad right"},
        {"Gamepad:LeftX-", "Stick left"}, {"Gamepad:LeftX+", "Stick right"}, {"Gamepad:LeftY-", "Stick up"}, {"Gamepad:LeftY+", "Stick down"},
        {"Gamepad:RightX-", "Right stick left"}, {"Gamepad:RightX+", "Right stick right"}, {"Gamepad:RightY-", "Right stick up"}, {"Gamepad:RightY+", "Right stick down"},
    };
    for (size_t i = 0; i < COUNT(SHORT); i++)
        if (strcmp(SHORT[i][0], name) == 0) { snprintf(out, capacity, "%s", SHORT[i][1]); return; }
    const char* colon = strchr(name, ':');
    snprintf(out, capacity, "%s", colon ? colon + 1 : name);
}

bool opx_input_hint(const OPXInput* input, const char* action, char* binding, size_t bindingSize, char* shown, size_t shownSize) {
    if (binding && bindingSize) snprintf(binding, bindingSize, "?");
    if (shown && shownSize) snprintf(shown, shownSize, "?");
    const OPXAction* a = input ? find_action(input, action) : NULL;
    if (!a || a->bindingCount == 0) return false;
    const OPXBinding* best = &a->bindings[0];   // the other device's, if this one has none
    for (int i = a->bindingCount - 1; i >= 0; i--) {
        const bool pad = a->bindings[i].kind == OPX_BIND_GAMEPAD || a->bindings[i].kind == OPX_BIND_GAMEPAD_AXIS;
        if (pad == (input->device == OPX_DEVICE_GAMEPAD)) best = &a->bindings[i];
    }
    char name[40];
    opx_input_binding_name(best, name, sizeof(name));
    if (binding && bindingSize) snprintf(binding, bindingSize, "%s", name);
    if (shown && shownSize) short_name(name, shown, shownSize);
    return true;
}
