// Unit tests for save files, axes, rebinding and text entry (no window needed)
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#include "opxium/opxium.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static bool near(float a, float b) { return fabsf(a - b) < 0.001f; }

static void write_file(const char* root, const char* rel, const char* text) {
    char path[OPX_PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", root, rel);
    FILE* f = fopen(path, "w");
    if (f) { fputs(text, f); fclose(f); }
}

static void test_saves(const OPXProject* project) {
    CHECK(!opx_save_exists(project, "slot1") && opx_save_load(project, "slot1") == NULL);

    OPXSave* save = opx_save_new();
    const double list[3] = {1, -2.5, 1e9};
    CHECK(opx_save_set_number(save, "coins", 12) && opx_save_set_number(save, "coins", 13));
    CHECK(opx_save_set_number(save, "exact", 0.1) && opx_save_set_bool(save, "won", true));
    CHECK(opx_save_set_string(save, "name", "Zo\xc3\xab \"Q\"\n") && opx_save_set_numbers(save, "list", list, 3));
    CHECK(opx_save_set_numbers(save, "empty", NULL, 0));
    CHECK(!opx_save_set_number(save, "bad", INFINITY) && !opx_save_set_string(save, "bad", NULL));
    CHECK(opx_save_write(project, "slot1", save));
    opx_save_free(save);

    CHECK(opx_save_exists(project, "slot1"));
    save = opx_save_load(project, "slot1");
    CHECK(save && opx_save_number(save, "coins", 0) == 13 && opx_save_number(save, "exact", 0) == 0.1);
    CHECK(opx_save_bool(save, "won", false) && strcmp(opx_save_string(save, "name", ""), "Zo\xc3\xab \"Q\"\n") == 0);
    double out[2] = {0};
    CHECK(opx_save_numbers(save, "list", out, 2) == 3 && out[1] == -2.5);
    // Wrong type or missing: the fallback
    CHECK(opx_save_number(save, "name", 7) == 7 && opx_save_bool(save, "coins", true) && opx_save_numbers(save, "won", out, 2) == 0);
    CHECK(opx_save_number(NULL, "coins", 5) == 5);

    // A damaged file falls back to the previous save, and saving again must not lose that backup
    opx_save_set_number(save, "coins", 99);
    CHECK(opx_save_write(project, "slot1", save));
    write_file(project->root, "saves/slot1.json", "{\"coins\": 9");
    OPXSave* old = opx_save_load(project, "slot1");
    CHECK(old && opx_save_number(old, "coins", 0) == 13);
    opx_save_free(old);
    CHECK(opx_save_write(project, "slot1", save));
    write_file(project->root, "saves/slot1.json", "");
    old = opx_save_load(project, "slot1");
    CHECK(old && opx_save_number(old, "coins", 0) == 13);
    opx_save_free(old);

    CHECK(opx_save_delete(project, "slot1") && !opx_save_exists(project, "slot1") && opx_save_delete(project, "slot1"));

    const char* const bad[] = {"", "../x", "a/b", "_controls", "-x", "a.b", "a b", NULL};
    for (int i = 0; bad[i]; i++) CHECK(!opx_save_write(project, bad[i], save));
    CHECK(!opx_save_write(project, NULL, save) && !opx_save_write(project, "ok", NULL));
    opx_save_free(save);
    opx_save_free(NULL);
}

static const char* const CONTROLS =
    "{\"actions\":{\"jump\":[\"Space\",\"Gamepad:A\"],\"left\":\"A\",\"right\":\"D\",\"fire\":\"Gamepad:RightTrigger\","
    "\"menu_up\":\"Gamepad:LeftY-\",\"wrong\":\"Gamepad:LeftX\"},"
    "\"axes\":{\"move_x\":[[\"Action:left\",\"Action:right\"],\"Gamepad:LeftX\"],\"move_y\":[[\"W\",\"S\"],\"Gamepad:LeftY\"],"
    "\"gas\":\"Gamepad:RightTrigger\",\"look\":\"Gamepad:RightY-\",\"bad\":[\"A\",[\"A\"],[\"A\",\"Nope\"],[\"Action:none\",\"A\"]]}}";

static void test_axes(void) {
    static OPXInput in;
    static OPXRawInput raw;
    opx_input_init(&in, NULL);
    CHECK(opx_input_parse_map(&in, CONTROLS));
    CHECK(in.actionCount == 6 && in.axisCount == 5);
    CHECK(in.actions[5].bindingCount == 0);   // a whole stick is not a button
    CHECK(in.axes[4].bindingCount == 0);

    memset(&raw, 0, sizeof(raw));
    raw.keys[GLFW_KEY_D] = true;
    opx_input_update_from(&in, &raw);
    CHECK(opx_axis(&in, "move_x") == 1 && opx_axis(&in, "move_y") == 0);
    raw.keys[GLFW_KEY_W] = true;
    opx_input_update_from(&in, &raw);
    Vec2 dir = opx_axis2(&in, "move_x", "move_y");
    CHECK(near(vec2_len(dir), 1) && dir.x > 0 && dir.y < 0);
    raw.keys[GLFW_KEY_A] = true;                 // both at once cancel out
    opx_input_update_from(&in, &raw);
    CHECK(opx_axis(&in, "move_x") == 0);

    memset(&raw, 0, sizeof(raw));
    raw.padAxes[GLFW_GAMEPAD_AXIS_LEFT_X] = 1;   // unplugged: ignored
    opx_input_update_from(&in, &raw);
    CHECK(opx_axis(&in, "move_x") == 0);
    raw.hasPad = true;
    opx_input_update_from(&in, &raw);
    CHECK(opx_axis(&in, "move_x") == 1);
    raw.padAxes[GLFW_GAMEPAD_AXIS_LEFT_X] = 0.1f;   // inside the dead zone
    opx_input_update_from(&in, &raw);
    CHECK(opx_axis(&in, "move_x") == 0);
    raw.padAxes[GLFW_GAMEPAD_AXIS_LEFT_X] = -0.575f;   // half way between the dead zone and the end
    raw.padAxes[GLFW_GAMEPAD_AXIS_LEFT_Y] = -0.8f;
    raw.padAxes[GLFW_GAMEPAD_AXIS_RIGHT_Y] = 1;
    raw.padAxes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] = 0.7f;
    opx_input_update_from(&in, &raw);
    CHECK(near(opx_axis(&in, "move_x"), -0.5f) && opx_axis(&in, "look") == -1);
    CHECK(opx_axis(&in, "gas") > 0.6f && opx_action_pressed(&in, "fire") && opx_action_down(&in, "menu_up"));
    CHECK(opx_axis(&in, "nothing") == 0);
}

static void test_binding_names(void) {
    const char* const names[] = {"Space", "A", "7", "F12", "LeftShift", "Comma", "Mouse:Left", "Mouse:Button4",
                                 "Gamepad:A", "Gamepad:LeftThumb", "Gamepad:LeftX", "Gamepad:LeftX+", "Gamepad:RightY-",
                                 "Gamepad:RightTrigger", NULL};
    for (int i = 0; names[i]; i++) {
        OPXBinding b;
        char name[32];
        CHECK(opx_input_parse_binding(names[i], &b));
        opx_input_binding_name(&b, name, sizeof(name));
        CHECK(strcmp(name, names[i]) == 0);
    }
    OPXBinding b;
    CHECK(opx_input_parse_binding("gamepad:lefty-", &b) && b.sign == -1);
    CHECK(!opx_input_parse_binding("Gamepad:RightTrigger+", &b) && !opx_input_parse_binding("Gamepad:+", &b));
    CHECK(!opx_input_parse_binding("Gamepad:", &b) && !opx_input_parse_binding("Action:left", &b));
}

static void test_rebinding(const OPXProject* project) {
    static OPXInput in;
    static OPXRawInput raw;
    write_file(project->root, "input/controls.json", CONTROLS);
    opx_input_init(&in, NULL);
    CHECK(opx_input_load_map(&in, project, "controls.json") && !opx_input_load_player_map(&in, project));

    memset(&raw, 0, sizeof(raw));
    CHECK(!opx_input_rebind(&in, "nope", 0) && !opx_input_rebind(&in, "jump", -1));
    CHECK(opx_input_rebind_state(&in) == OPX_REBIND_NONE);

    // Asked for with a mouse click that is still held: that click is not the answer
    CHECK(opx_input_rebind(&in, "left", 0));
    raw.mouse[0] = true;
    opx_input_update_from(&in, &raw);
    CHECK(opx_input_rebind_state(&in) == OPX_REBIND_WAITING);
    raw.mouse[0] = false;
    opx_input_update_from(&in, &raw);
    raw.keys[GLFW_KEY_J] = true;
    opx_input_update_from(&in, &raw);
    CHECK(opx_input_rebind_state(&in) == OPX_REBIND_DONE && opx_input_rebind_state(&in) == OPX_REBIND_NONE);
    opx_input_update_from(&in, &raw);
    CHECK(!opx_action_down(&in, "left"));         // choosing the key does not use it
    raw.keys[GLFW_KEY_J] = false;
    opx_input_update_from(&in, &raw);
    raw.keys[GLFW_KEY_J] = true;
    opx_input_update_from(&in, &raw);
    CHECK(opx_action_pressed(&in, "left") && opx_axis(&in, "move_x") == -1);   // the axis follows
    raw.keys[GLFW_KEY_J] = false;
    opx_input_update_from(&in, &raw);

    // Escape cancels; a slot past the end adds a binding; a stick push works
    CHECK(opx_input_rebind(&in, "left", 0));
    opx_input_update_from(&in, &raw);
    raw.keys[GLFW_KEY_ESCAPE] = true;
    opx_input_update_from(&in, &raw);
    CHECK(opx_input_rebind_state(&in) == OPX_REBIND_CANCELLED && in.actions[1].bindings[0].code == GLFW_KEY_J);
    raw.keys[GLFW_KEY_ESCAPE] = false;
    CHECK(opx_input_rebind(&in, "jump", 7));
    opx_input_update_from(&in, &raw);
    raw.hasPad = true;
    raw.padAxes[GLFW_GAMEPAD_AXIS_RIGHT_X] = -0.9f;
    opx_input_update_from(&in, &raw);
    CHECK(opx_input_rebind_state(&in) == OPX_REBIND_DONE && in.actions[0].bindingCount == 3);
    CHECK(in.actions[0].bindings[2].kind == OPX_BIND_GAMEPAD_AXIS && in.actions[0].bindings[2].sign == -1);

    const char* user = opx_input_binding_user(&in, &in.actions[1].bindings[0], "jump");
    CHECK(user && strcmp(user, "left") == 0 && !opx_input_binding_user(&in, &in.actions[1].bindings[0], "left"));

    // Saved apart from the defaults, loaded over them, and forgotten again
    CHECK(opx_input_save_player_map(&in, project));
    static OPXInput again;
    opx_input_init(&again, NULL);
    CHECK(opx_input_load_map(&again, project, "controls.json") && again.actions[1].bindings[0].code == GLFW_KEY_A);
    CHECK(opx_input_load_player_map(&again, project));
    CHECK(again.actions[1].bindings[0].code == GLFW_KEY_J && again.actions[0].bindingCount == 3);
    CHECK(again.axisCount == 5);
    CHECK(opx_input_reset_player_map(&again, project) && again.actions[1].bindings[0].code == GLFW_KEY_A);
    CHECK(!opx_input_load_player_map(&again, project));
}

static void type(OPXInput* in, const char* ascii, uint32_t extra) {
    static OPXRawInput raw;
    memset(&raw, 0, sizeof(raw));
    for (const char* c = ascii; *c; c++) raw.typed[raw.typedCount++] = (uint32_t)(unsigned char)*c;
    if (extra) raw.typed[raw.typedCount++] = extra;
    raw.keys[GLFW_KEY_SPACE] = true;   // typing holds keys down as well
    opx_input_update_from(in, &raw);
}

static void test_text(void) {
    static OPXInput in;
    static OPXRawInput none;
    opx_input_init(&in, NULL);
    opx_input_parse_map(&in, CONTROLS);
    OPXTextField field = {.text = "Al"};
    opx_input_text_begin(&in, &field);
    type(&in, "ex", 0xEB);
    CHECK(strcmp(field.text, "Alex\xc3\xab") == 0 && !opx_action_down(&in, "jump"));
    type(&in, "", 8);                                // removes the whole two-byte letter
    CHECK(strcmp(field.text, "Alex") == 0);
    type(&in, "", 0x1F600);
    type(&in, "", 8);
    CHECK(strcmp(field.text, "Alex") == 0 && field.state == OPX_TEXT_EDITING);
    type(&in, "!", 13);
    CHECK(strcmp(field.text, "Alex!") == 0 && field.state == OPX_TEXT_SUBMITTED && in.textField == NULL);
    type(&in, "zzz", 0);                             // done: no more typing, and the held key is ignored
    CHECK(strcmp(field.text, "Alex!") == 0 && !opx_action_down(&in, "jump"));
    opx_input_update_from(&in, &none);
    type(&in, "", 0);
    CHECK(opx_action_pressed(&in, "jump"));

    memset(&field, 0, sizeof(field));                // full: ignores more, deletes from empty safely
    opx_input_text_begin(&in, &field);
    type(&in, "", 8);
    CHECK(field.text[0] == '\0');
    for (int i = 0; i < 20; i++) type(&in, "0123456789", 0);
    CHECK(strlen(field.text) == OPX_TEXT_FIELD_MAX - 1);
    type(&in, "", 27);
    CHECK(field.state == OPX_TEXT_CANCELLED);
}

int main(void) {
    const char* tmp = getenv("TMPDIR");
    OPXProject project = {0};
    snprintf(project.root, sizeof(project.root), "%s/opxium-save-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    if (!mkdtemp(project.root)) { perror("mkdtemp"); return 1; }
    unsetenv("OPXIUM_SAVE_DIR");
    char path[OPX_PATH_MAX + 16];
    snprintf(path, sizeof(path), "%s/input", project.root);
    mkdir(path, 0755);

    test_saves(&project);
    test_axes();
    test_binding_names();
    test_rebinding(&project);
    test_text();

    char cmd[OPX_PATH_MAX + 16];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", project.root);
    if (system(cmd) != 0) fprintf(stderr, "warning: could not remove %s\n", project.root);
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
