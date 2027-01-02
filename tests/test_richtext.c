// Unit tests for rich text, the typewriter, messages, the order of letters, plurals, key hints and recordings
#include "opxium/access.h"
#include "opxium/input.h"
#include "opxium/random.h"
#include "opxium/replay.h"
#include "opxium/richtext.h"
#include "opxium/translate.h"
#include "opxium/widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "system.h"

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static OPXUIRenderer renderer;
static OPXSpriteRenderer sprites;
static OPXClayUI clay;

static void start(void) {
    FILE* f = fopen("resources/fonts/default.ttf", "rb");
    if (!f) { fprintf(stderr, "Run the tests from the engine folder\n"); exit(1); }
    fseek(f, 0, SEEK_END);
    size_t size = (size_t)ftell(f);
    rewind(f);
    unsigned char* data = malloc(size);
    if (fread(data, 1, size, f) != size) exit(1);
    fclose(f);
    CHECK(opx_fonts_init(&renderer.fonts, 1024));
    CHECK(opx_fonts_add(&renderer.fonts, data, size) == 0);
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) renderer.mapped[i] = malloc(sizeof(OPXUIVertex) * OPX_UI_MAX_VERTICES);
    renderer.sprites = &sprites;
    CHECK(opx_clay_ui_init(&clay, &renderer, 800, 600));
}


static OPXInput keys;

static void begin(void) {
    OPXUIInput input = {.mouseX = -1, .mouseY = -1};
    clay.keyboard = &keys;
    opx_uirender_begin(&renderer, 0, 800, 600, 1);
    opx_clay_ui_begin(&clay, &input, 800, 600, 1.0f / 60);
}

static uint32_t end(void) { opx_clay_ui_end(&clay, 1.0f / 60); return renderer.vertexCount; }

// How much room the text takes, and how many letters are drawn
static float highest(void) {
    float most = 0;
    for (uint32_t i = 0; i < renderer.vertexCount; i++) most = fmaxf(most, renderer.mapped[0][i].pos[1]);
    return most;
}

static void test_rich(void) {
    begin(); opx_ui_rich("abc def");
    CHECK(end() == 6 * 6);                                  // six letters
    begin(); opx_ui_rich("[accent]abc[/] [#FF0000]def[/]");
    CHECK(end() == 6 * 6);
    CHECK(renderer.mapped[0][0].color[2] > 0.9f && renderer.mapped[0][18].color[0] > 0.99f && renderer.mapped[0][18].color[1] < 0.01f);
    begin(); opx_ui_rich("[no] [[accent]");                 // not a tag; an escaped one
    CHECK(end() == (4 + 8) * 6);
    begin(); opx_ui_rich("[/][/][accent][shake]a[wave]b");  // more ends than beginnings, and none at all
    CHECK(end() == 2 * 6);
    begin(); opx_ui_rich("%s", "");
    CHECK(end() == 0);

    begin(); opx_ui_rich("aaaa bbbb cccc dddd");
    end();
    const float one = highest();
    begin(); opx_ui_width(60); opx_ui_rich("aaaa bbbb cccc dddd");
    end();
    CHECK(highest() > one * 2);                             // wraps
    begin(); opx_ui_rich("a\nb\n\nc");
    CHECK(end() == 3 * 6 && highest() > one * 2.5f);
    begin(); opx_ui_rich("[big]aaaa");
    end();
    CHECK(highest() > one * 1.2f);
    opx_access()->textScale = 2;
    begin(); opx_ui_rich("aaaa");
    end();
    CHECK(highest() > one * 1.7f);
    opx_access()->textScale = 1;
}

static void test_typewriter(void) {
    OPXTypewriter t = {.speed = 10};
    const char* text = "Ab[accent]c[/].[wait:1] d";
    CHECK(opx_typewriter(&t, text, 0.1001f) && (int)t.shown == 1);
    CHECK(!opx_typewriter(&t, text, 0.05f));
    begin(); opx_ui_rich_typed(&t, text);
    CHECK(end() == 6);
    opx_typewriter(&t, text, 0.25f);
    CHECK((int)t.shown == 4);                               // "Abc."
    opx_typewriter(&t, text, 1.0f);
    CHECK((int)t.shown == 4);                               // rests at the dot, and waits
    opx_typewriter(&t, text, 5.0f);
    CHECK(t.done);
    begin(); opx_ui_rich_typed(&t, text);
    CHECK(end() == 5 * 6);
    opx_typewriter(&t, "Next", 0.0f);
    CHECK(!t.done && t.shown == 0);
    opx_typewriter_finish(&t);
    CHECK(t.done);
    OPXTypewriter empty = {0};
    opx_typewriter(&empty, "", 1);
    CHECK(empty.done);
}

static void test_log(void) {
    static OPXLog log;
    for (int i = 0; i < 130; i++) opx_log(&log, "Line %d", i);
    CHECK(log.count == OPX_LOG_LINES && strcmp(log.lines[log.first], "Line 30") == 0);
    for (int i = 0; i < 3; i++) { begin(); opx_ui_log(&log, 200, 100); CHECK(end() > 0); }
    CHECK(log.end < -500);                                  // it knows where the end is
    CHECK(renderer.vertexCount < 12 * 7 * 6);               // and only what can be seen is drawn
}

static bool same(const char* text, const uint32_t* want, int count) {
    uint32_t got[64];
    const int n = opx_text_visual(text, (int)strlen(text), got, 64);
    for (int i = 0; i < n && i < count; i++) if (got[i] != want[i]) { fprintf(stderr, "%d: %04X, not %04X\n", i, got[i], want[i]); return false; }
    return n == count;
}

static void test_order(void) {
    CHECK(same("ab 1", (uint32_t[]){'a', 'b', ' ', '1'}, 4));
    CHECK(same("אבג", (uint32_t[]){0x5D2, 0x5D1, 0x5D0}, 3));
    CHECK(same("אב 12 גד", (uint32_t[]){0x5D3, 0x5D2, ' ', '1', '2', ' ', 0x5D1, 0x5D0}, 8));
    CHECK(same("ab אב c", (uint32_t[]){'a', 'b', ' ', 0x5D1, 0x5D0, ' ', 'c'}, 7));
    CHECK(same("(א)", (uint32_t[]){'(', 0x5D0, ')'}, 3));   // turned, and still opening first
    CHECK(opx_text_is_rtl("12 אב", 7) && !opx_text_is_rtl("a אב", 6) && !opx_text_is_rtl("12", 2));
    // Arabic: beh alone; beh beh beh: start, middle, end; lam and alef are one; alef does not join on
    CHECK(same("ب", (uint32_t[]){0xFE8F}, 1));
    CHECK(same("ببب", (uint32_t[]){0xFE90, 0xFE92, 0xFE91}, 3));
    CHECK(same("لا", (uint32_t[]){0xFEFB}, 1));
    CHECK(same("اب", (uint32_t[]){0xFE8F, 0xFE8D}, 2));
    // Urhobo: the accent takes no room
    const char* plain = "ẹ", *accent = "ẹ\xCC\x81";
    CHECK(opx_fonts_width(&renderer.fonts, 0, plain, (int)strlen(plain), 20, 0) == opx_fonts_width(&renderer.fonts, 0, accent, (int)strlen(accent), 20, 0));
    CHECK(opx_fonts_width(&renderer.fonts, 0, plain, (int)strlen(plain), 20, 0) > 5);
}

static void test_plurals(void) {
    CHECK(strcmp(opx_plural_form("en", 1), "one") == 0 && strcmp(opx_plural_form("en-GB", 0), "other") == 0);
    CHECK(strcmp(opx_plural_form("fr", 0), "one") == 0 && strcmp(opx_plural_form("ja", 1), "other") == 0);
    CHECK(strcmp(opx_plural_form("ru", 21), "one") == 0 && strcmp(opx_plural_form("ru", 11), "many") == 0 && strcmp(opx_plural_form("ru", 22), "few") == 0);
    CHECK(strcmp(opx_plural_form("pl", 1), "one") == 0 && strcmp(opx_plural_form("pl", 12), "many") == 0);
    CHECK(strcmp(opx_plural_form("ar", 103), "few") == 0 && strcmp(opx_plural_form("ar", 2), "two") == 0);
    opx_language_text("{\"wolves\": {\"one\": \"{0} wolf near {1}\", \"other\": \"{0} wolves near {1}\"}}");
    CHECK(strcmp(opx_trn("wolves", 1, "Riverton"), "1 wolf near Riverton") == 0);
    CHECK(strcmp(opx_trn("wolves", 5, "Riverton"), "5 wolves near Riverton") == 0);
    CHECK(strcmp(opx_trn("missing", 5), "missing") == 0);
    opx_language_clear();
}

static void test_hints(void) {
    CHECK(opx_input_parse_map(&keys, "{\"actions\": {\"hit\": [\"J\", \"Gamepad:X\"], \"run\": [\"LeftShift\"], \"none\": []}}"));
    OPXRawInput raw = {0};
    char name[32], shown[32];
    CHECK(opx_input_hint(&keys, "hit", name, 32, shown, 32) && strcmp(name, "J") == 0 && strcmp(shown, "J") == 0);
    raw.hasPad = true;
    raw.padButtons[GLFW_GAMEPAD_BUTTON_A] = true;
    opx_input_update_from(&keys, &raw);
    CHECK(keys.device == OPX_DEVICE_GAMEPAD && opx_input_hint(&keys, "hit", name, 32, shown, 32) && strcmp(name, "Gamepad:X") == 0 && strcmp(shown, "X") == 0);
    CHECK(opx_input_hint(&keys, "run", NULL, 0, shown, 32) && strcmp(shown, "Shift") == 0);   // it has no button
    CHECK(!opx_input_hint(&keys, "none", name, 32, shown, 32) && strcmp(shown, "?") == 0);
    begin(); opx_ui_rich("Press [key:hit] now");
    CHECK(end() > 9 * 6);
    raw.padButtons[GLFW_GAMEPAD_BUTTON_A] = false;
    opx_input_update_from(&keys, &raw);
    CHECK(keys.device == OPX_DEVICE_GAMEPAD);
    raw.keys[GLFW_KEY_J] = true;
    opx_input_update_from(&keys, &raw);
    CHECK(keys.device == OPX_DEVICE_KEYBOARD);

    // Tap instead of hold
    keys.tapToHold = true;
    for (int i = 0; i < keys.actionCount; i++) keys.actions[i].held = true;
    const bool pressed[] = {false, true, false, false, true, true, false};
    const bool down[]    = {false, true, true, true, false, false, false};
    for (int i = 0; i < 7; i++) {
        raw.keys[GLFW_KEY_J] = pressed[i];
        opx_input_update_from(&keys, &raw);
        CHECK(opx_action_down(&keys, "hit") == down[i]);
    }
}

static void test_replay(void) {
    char dir[1024], path[1100];
    CHECK(make_temp_dir(dir, sizeof(dir), "opxium-replay"));
    snprintf(path, sizeof(path), "%s/a.opxr", dir);
    OPXReplay* r = opx_replay_open(path, true);
    const int random = opx_rand_int(0, 1000000);
    OPXRawInput raw = {0};
    for (int i = 0; i < 100; i++) {
        raw.keys[GLFW_KEY_A] = i % 7 < 3;
        raw.mousePosition.x = (float)i;
        raw.time = i * 0.016;
        float dt = 0.016f + (float)i * 0.0001f;
        CHECK(opx_replay_frame(r, &raw, &dt));
    }
    opx_replay_close(r);
    r = opx_replay_open(path, false);
    CHECK(r && opx_rand_int(0, 1000000) == random);
    for (int i = 0; r && i < 100; i++) {
        float dt = 0;
        CHECK(opx_replay_frame(r, &raw, &dt) && raw.keys[GLFW_KEY_A] == (i % 7 < 3) && raw.mousePosition.x == (float)i && dt == 0.016f + (float)i * 0.0001f);
    }
    float dt;
    CHECK(r && !opx_replay_frame(r, &raw, &dt));
    opx_replay_close(r);
    CHECK(opx_replay_open("resources/fonts/default.ttf", false) == NULL);
    remove_temp_dir(dir);
}

int main(void) {
    start();
    test_rich();
    test_typewriter();
    test_log();
    test_order();
    test_plurals();
    test_hints();
    test_replay();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("Rich text, text order, plural, hint and recording tests passed\n");
    return 0;
}
