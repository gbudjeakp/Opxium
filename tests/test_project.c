// Unit tests for the project layout and input action map (no GPU or window needed)
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#include "opxium/project.h"
#include "opxium/input.h"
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

static void make_dir(const char* root, const char* name) {
    char path[OPX_PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", root, name);
    mkdir(path, 0755);
}

static void write_file(const char* root, const char* rel, const char* text) {
    char path[OPX_PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", root, rel);
    FILE* f = fopen(path, "w");
    if (f) { fputs(text, f); fclose(f); }
}

static void test_project_layout(const char* root) {
    OPXProject project;

    CHECK(opx_project_open(&project, root) == OPXIUM_ERROR_PROJECT_INVALID);

    for (int i = 0; i < OPX_DIR_COUNT; i++) make_dir(root, opx_project_dir_name((OPXProjectDir)i));
    CHECK(opx_project_open(&project, root) == OPXIUM_SUCCESS);
    CHECK(opx_project_open(&project, "/definitely/not/here") == OPXIUM_ERROR_PROJECT_INVALID);
}

static void test_path_resolution(const char* root) {
    OPXProject project;
    CHECK(opx_project_open(&project, root) == OPXIUM_SUCCESS);

    char out[OPX_PATH_MAX], expected[OPX_PATH_MAX];
    CHECK(opx_project_resolve(&project, OPX_DIR_ASSETS, "textures/a.png", out, sizeof(out)));
    snprintf(expected, sizeof(expected), "%s/assets/textures/a.png", root);
    CHECK(strcmp(out, expected) == 0);

    CHECK(!opx_project_resolve(&project, OPX_DIR_ASSETS, "../secret", out, sizeof(out)));
    CHECK(!opx_project_resolve(&project, OPX_DIR_ASSETS, "a/../../secret", out, sizeof(out)));
    CHECK(!opx_project_resolve(&project, OPX_DIR_ASSETS, "/etc/passwd", out, sizeof(out)));
    CHECK(!opx_project_resolve(&project, OPX_DIR_ASSETS, "a\\b", out, sizeof(out)));
    CHECK(opx_project_resolve(&project, OPX_DIR_ASSETS, "..hidden", out, sizeof(out)));
    CHECK(!opx_project_resolve(&project, OPX_DIR_ASSETS, "textures/a.png", out, 8));
}

static void test_game_config(const char* root) {
    OPXProject project;
    CHECK(opx_project_open(&project, root) == OPXIUM_SUCCESS);

    OpxiumConfig config = {0};
    config.windowWidth = 800;
    config.windowHeight = 600;
    config.appName = "default";

    opx_project_load_config(&project, &config); // no game.json yet
    CHECK(config.windowWidth == 800 && strcmp(config.appName, "default") == 0);

    write_file(root, "config/game.json", "{\"title\":\"My Game\",\"width\":1024,\"validation\":false}");
    opx_project_load_config(&project, &config);
    CHECK(strcmp(config.appName, "My Game") == 0);
    CHECK(config.windowWidth == 1024 && config.windowHeight == 600);
    CHECK(!config.enableValidation);
}

static void test_bindings(void) {
    OPXBinding b;
    CHECK(opx_input_parse_binding("Space", &b) && b.kind == OPX_BIND_KEY && b.code == GLFW_KEY_SPACE);
    CHECK(opx_input_parse_binding("a", &b) && b.code == GLFW_KEY_A);
    CHECK(opx_input_parse_binding("7", &b) && b.code == GLFW_KEY_7);
    CHECK(opx_input_parse_binding("F5", &b) && b.code == GLFW_KEY_F5);
    CHECK(opx_input_parse_binding("leftshift", &b) && b.code == GLFW_KEY_LEFT_SHIFT);
    CHECK(opx_input_parse_binding("Mouse:Left", &b) && b.kind == OPX_BIND_MOUSE);
    CHECK(opx_input_parse_binding("Gamepad:A", &b) && b.kind == OPX_BIND_GAMEPAD &&
          b.code == GLFW_GAMEPAD_BUTTON_A);
    CHECK(!opx_input_parse_binding("F13", &b));
    CHECK(!opx_input_parse_binding("Gamepad:Nope", &b));
    CHECK(!opx_input_parse_binding("", &b));
}

static void test_action_map(void) {
    OPXInput input;
    opx_input_init(&input, NULL);

    CHECK(opx_input_parse_map(&input, "{\"actions\":{\"jump\":[\"Space\",\"Gamepad:A\"],"
                                      "\"quit\":\"Escape\",\"bad\":[\"Nope\"]}}"));
    CHECK(input.actionCount == 3);
    CHECK(input.actions[0].bindingCount == 2);
    CHECK(input.actions[1].bindingCount == 1);
    CHECK(input.actions[2].bindingCount == 0); // unknown binding skipped

    opx_input_update(&input); // no window: nothing is ever down
    CHECK(!opx_action_down(&input, "jump"));
    CHECK(!opx_action_pressed(&input, "missing"));

    CHECK(!opx_input_parse_map(&input, "not json"));
    CHECK(!opx_input_parse_map(&input, "{\"nope\":1}"));
}

int main(void) {
    const char* tmp = getenv("TMPDIR");
    char root[OPX_PATH_MAX];
    snprintf(root, sizeof(root), "%s/opxium-test-XXXXXX", tmp && *tmp ? tmp : "/tmp");
    if (!mkdtemp(root)) { perror("mkdtemp"); return 1; }

    test_project_layout(root);
    test_path_resolution(root);
    test_game_config(root);
    test_bindings();
    test_action_map();

    char cmd[OPX_PATH_MAX + 16];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
    if (system(cmd) != 0) fprintf(stderr, "warning: could not remove %s\n", root);

    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
