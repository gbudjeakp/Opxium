// Unit tests for the project layout and input action map (no GPU or window needed)
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#include "opxium/project.h"
#include "opxium/input.h"
#include "opxium/save.h"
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

// A game packed by `opxium share`: no folders for code, and saves in the player's own folder
static void test_shared(const char* root) {
    char packed[OPX_PATH_MAX], home[OPX_PATH_MAX], expected[OPX_PATH_MAX], out[OPX_PATH_MAX];
    snprintf(packed, sizeof(packed), "%s/packed", root);
    snprintf(home, sizeof(home), "%s/home", root);
    mkdir(packed, 0755);
    mkdir(home, 0755);
    make_dir(packed, "config");
    write_file(packed, "config/game.json", "{\"title\": \"My Game\", \"validation\": true, \"hotReload\": true}");

    char* oldHome = getenv("HOME") ? strdup(getenv("HOME")) : NULL;
    setenv("HOME", home, 1);
    unsetenv("XDG_DATA_HOME");
    unsetenv("OPXIUM_ROOT");
    OPXProject project;
    CHECK(opx_project_open(&project, packed) == OPXIUM_ERROR_PROJECT_INVALID);   // not packed yet
    CHECK(opx_project_open(&project, root) == OPXIUM_SUCCESS && !project.shared && !project.saves[0]);

    write_file(packed, OPX_SHARED_MARK, "My Game\n");
    CHECK(opx_project_open(&project, packed) == OPXIUM_SUCCESS && project.shared);
    OpxiumConfig config = {0};
    opx_project_load_config(&project, &config);
    CHECK(strcmp(config.appName, "My Game") == 0 && !config.enableValidation && !config.hotReload);
#ifdef __APPLE__
    snprintf(expected, sizeof(expected), "%s/Library/Application Support/My Game", home);
#else
    snprintf(expected, sizeof(expected), "%s/.local/share/My Game", home);
#endif
    CHECK(strcmp(project.saves, expected) == 0);
    CHECK(opx_engine_resource_path("a.spv", out, sizeof(out)));
    snprintf(expected, sizeof(expected), "%s/engine/a.spv", packed);
    CHECK(strcmp(out, expected) == 0);

    OPXSave* save = opx_save_new();
    opx_save_set_number(save, "coins", 3);
    CHECK(opx_save_write(&project, "slot", save) && opx_save_exists(&project, "slot"));   // makes the folders
    opx_save_free(save);
    snprintf(expected, sizeof(expected), "%s/slot.json", project.saves);
    CHECK(access(expected, F_OK) == 0);

    write_file(packed, OPX_SHARED_MARK, "../elsewhere\n");
    CHECK(opx_project_open(&project, packed) == OPXIUM_SUCCESS && !project.saves[0]);
    CHECK(!opx_project_find_shared(out, sizeof(out)));   // this test is not a packed game
    if (oldHome) setenv("HOME", oldHome, 1);
    free(oldHome);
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
    test_shared(root);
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
