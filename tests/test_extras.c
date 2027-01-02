// Unit tests for mods, chunks, cloud saves, real-time timers, the lobby, touch, several gamepads, bags on
// the screen, work on many entities at once, and the console (no GPU or window needed)
#include "opxium/opxium.h"
#include "system.h"
#include "../src/core/platform.h"
#include <math.h>

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static void write_file(const char* root, const char* name, const char* text) {
    char path[OPX_PATH_MAX];
    snprintf(path, sizeof(path), "%s/%s", root, name);
    for (char* p = path + strlen(root) + 1; (p = strchr(p, '/')); p++) { *p = '\0'; mkdir(path, 0755); *p = '/'; }
    FILE* f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fputs(text, f);
    fclose(f);
}

static bool reads(const OPXProject* p, OPXProjectDir dir, const char* file, const char* text) {
    char* got = opx_project_read_file(p, dir, file, NULL);
    const bool same = got && strcmp(got, text) == 0;
    free(got);
    return same;
}

static void test_mods(const char* root) {
    static const char* const DIRS[] = {"audio", "input", "scripts", "ui"};
    for (int i = 0; i < 4; i++) { char p[OPX_PATH_MAX]; snprintf(p, sizeof(p), "%s/%s", root, DIRS[i]); mkdir(p, 0755); }
    write_file(root, "assets/a.txt", "game");
    write_file(root, "assets/b.txt", "game");
    write_file(root, "scenes/one.txt", "game");
    write_file(root, "config/game.json", "{\"mods\": true}");
    write_file(root, "mods/ana/assets/a.txt", "ana");
    write_file(root, "mods/ana/config/game.json", "{\"title\": \"Taken over\"}");
    write_file(root, "mods/ana/mod.json", "{\"title\": \"Ana's\", \"about\": 3}");
    write_file(root, "mods/ben/assets/a.txt", "ben");
    write_file(root, "mods/ben/scenes/two.txt", "ben");
    write_file(root, "mods/.hidden/assets/b.txt", "no");

    OPXProject p;
    OpxiumConfig config = {0};
    CHECK(opx_project_open(&p, root) == OPXIUM_SUCCESS);
    CHECK(reads(&p, OPX_DIR_ASSETS, "a.txt", "game"));   // not before they are turned on
    opx_project_load_config(&p, &config);
    CHECK(config.mods && p.modCount == 2 && p.title[0] == '\0');
    CHECK(reads(&p, OPX_DIR_ASSETS, "a.txt", "ben") && reads(&p, OPX_DIR_ASSETS, "b.txt", "game"));
    CHECK(reads(&p, OPX_DIR_SCENES, "two.txt", "ben") && reads(&p, OPX_DIR_CONFIG, "game.json", "{\"mods\": true}"));
    char out[OPX_PATH_MAX];
    CHECK(!opx_project_resolve(&p, OPX_DIR_ASSETS, "../../config/game.json", out, sizeof(out)));

    OPXMod mods[4];
    CHECK(opx_mods_list(&p, mods, 4) == 2 && strcmp(mods[0].title, "Ana's") == 0 && mods[0].about[0] == '\0' && strcmp(mods[1].title, "ben") == 0);
    CHECK(opx_mods_list(&p, mods, 1) == 1);
    CHECK(opx_mod_turn(&p, "ben", false) && p.modCount == 1 && reads(&p, OPX_DIR_ASSETS, "a.txt", "ana"));
    CHECK(opx_mods_list(&p, mods, 4) == 2 && mods[0].on && !mods[1].on);
    CHECK(opx_mod_turn(&p, "ben", true) && reads(&p, OPX_DIR_ASSETS, "a.txt", "ben"));
}

static void test_cloud(const char* root) {
    char cloudDir[OPX_PATH_MAX], one[OPX_PATH_MAX], two[OPX_PATH_MAX];
    snprintf(cloudDir, sizeof(cloudDir), "%s/cloud", root);
    snprintf(one, sizeof(one), "%s/one", root);
    snprintf(two, sizeof(two), "%s/two", root);
    mkdir(one, 0755);
    mkdir(two, 0755);
    OPXProject a = {0}, b = {0};
    snprintf(a.root, sizeof(a.root), "%s", one);
    snprintf(b.root, sizeof(b.root), "%s", two);
    const OPXCloud cloud = opx_cloud_folder(cloudDir);
    CHECK(opx_cloud_sync(&a, &cloud, "slot1") == OPX_CLOUD_SAME);   // nothing anywhere
    OPXSave* s = opx_save_new();
    opx_save_set_number(s, "coins", 5);
    opx_save_describe(s, "Town", 10);
    opx_save_set_number(opx_save_group(s, "_about"), "when", 1000);
    CHECK(opx_save_write(&a, "slot1", s));
    CHECK(opx_cloud_sync(&a, &cloud, "slot1") == OPX_CLOUD_SENT && opx_cloud_sync(&a, &cloud, "slot1") == OPX_CLOUD_SAME);
    CHECK(opx_cloud_sync(&b, &cloud, "slot1") == OPX_CLOUD_RECEIVED);
    OPXSave* got = opx_save_load(&b, "slot1");
    CHECK(opx_save_number(got, "coins", 0) == 5);
    opx_save_free(got);
    opx_save_set_number(s, "coins", 9);
    opx_save_set_number(opx_save_group(s, "_about"), "when", 2000);
    CHECK(opx_save_write(&b, "slot1", s));
    CHECK(opx_cloud_sync(&a, &cloud, "slot1") == OPX_CLOUD_SAME);
    CHECK(opx_cloud_sync(&b, &cloud, "slot1") == OPX_CLOUD_SENT && opx_cloud_sync(&a, &cloud, "slot1") == OPX_CLOUD_RECEIVED);
    write_file(root, "cloud/slot1.json", "{\"half\": ");   // a broken one does not win
    CHECK(opx_cloud_sync(&a, &cloud, "slot1") == OPX_CLOUD_SENT);
    CHECK(opx_cloud_sync(&a, &cloud, "../slot1") == OPX_CLOUD_FAILED);
    opx_save_free(s);
}

static void test_timers(void) {
    OPXSave* s = opx_save_new();
    CHECK(opx_wait_left(s, "sword") == 0 && !opx_wait_done(s, "sword"));
    opx_wait_start(s, "sword", 3600);
    CHECK(opx_wait_left(s, "sword") > 3500 && !opx_wait_done(s, "sword"));
    opx_save_set_number(opx_save_group(opx_save_group(s, "timers"), "sword"), "from", opx_real_time() - 4000);   // an hour later
    CHECK(opx_wait_left(s, "sword") == 0 && opx_wait_done(s, "sword") && !opx_wait_done(s, "sword"));
    opx_wait_start(s, "sword", 60);
    opx_save_set_number(opx_save_group(opx_save_group(s, "timers"), "sword"), "from", opx_real_time() + 9999);   // the clock turned back
    CHECK(opx_wait_left(s, "sword") == 60);
    opx_save_free(s);
}

// ── Chunks ────────────────────────────────────────────────────────────────────

typedef struct { int came, went, wrong; } Squares;
static void* make_square(void* game, int x, int y) { (void)game; int* n = malloc(sizeof(int)); if (n) *n = x * 100 + y; return n; }
static void square_comes(void* game, int x, int y, void* made) { Squares* s = game; s->came++; if (!made || *(int*)made != x * 100 + y) s->wrong++; }
static void square_goes(void* game, int x, int y, void* made) { Squares* s = game; s->went++; if (!made || *(int*)made != x * 100 + y) s->wrong++; free(made); }

static void test_chunks(void) {
    Squares s = {0};
    OPXChunks* c = opx_chunks_make(&(OPXChunkRules){.size = 100, .reach = 120, .make = make_square, .come = square_comes, .go = square_goes, .game = &s});
    Vec2 hero = vec2(50, 50);
    opx_chunks_update_all(c, &hero, 1);
    CHECK(s.came == opx_chunks_count(c) && s.came == 9 && s.wrong == 0);
    CHECK(opx_chunks_there(c, vec2(-50, 149)) && !opx_chunks_there(c, vec2(-150, 50)) && opx_chunks_made(c, 1, 1) && !opx_chunks_made(c, 5, 5));
    hero = vec2(80, 50);   // a little way and back: nothing comes and goes each time
    opx_chunks_update_all(c, &hero, 1);
    const int came = s.came;
    for (int i = 0; i < 10; i++) { hero.x = i % 2 ? 50.0f : 80.0f; opx_chunks_update_all(c, &hero, 1); }
    CHECK(s.came == came && s.went == 0);
    hero = vec2(5050, 50);   // far away, with a few at a time
    for (int i = 0; i < 2000 && !(opx_chunks_there(c, hero) && opx_chunks_count(c) == 9); i++) {
        const int before = s.came;
        opx_chunks_update(c, &hero, 1);
        CHECK(s.came - before <= 2);
        const double until = opx_platform_time() + 0.001;
        while (opx_platform_time() < until) {}
    }
    CHECK(opx_chunks_count(c) == 9 && s.came - s.went == 9 && s.wrong == 0);
    const Vec2 two[2] = {vec2(5050, 50), vec2(-5050, -50)};
    opx_chunks_update(c, two, 2);   // some are being made when it all ends
    opx_chunks_free(c);
    CHECK(s.wrong == 0 && s.went >= s.came);
}

// ── Many entities ─────────────────────────────────────────────────────────────

static OPXComponentID NUMBER;
static void add_one(OPXWorld* w, OPXEntity e, void* data) { (void)data; ++*(int*)opx_component_get(w, e, NUMBER); }

static void test_parallel(void) {
    static OPXWorld w;
    opx_world_init(&w);
    NUMBER = opx_component_register(&w, sizeof(int));
    OPXComponentID other = opx_component_register(&w, sizeof(int));
    enum { N = 20000 };
    for (int i = 0; i < N; i++) {
        OPXEntity e = opx_entity_create(&w);
        *(int*)opx_component_add(&w, e, i % 3 ? NUMBER : other) = 0;
    }
    for (int i = 0; i < 20; i++) opx_world_each_parallel(&w, 1ULL << NUMBER, add_one, NULL);
    int wrong = 0;
    for (uint32_t e = 0; e < N; e++) {
        const int* n = opx_component_get(&w, e, e % 3 ? NUMBER : other);
        if (*n != (e % 3 ? 20 : 0)) wrong++;
    }
    CHECK(wrong == 0);
    opx_world_destroy(&w);
}

// ── Lobby ─────────────────────────────────────────────────────────────────────

static void listen(OPXNet* net, OPXLobby* l) {
    OPXNetEvent e;
    opx_net_update(net);
    while (opx_net_next(net, &e)) opx_lobby_event(l, net, &e);
}

static void test_lobby(void) {
    OPXNet* host = opx_net_host(0, 4);
    CHECK(host != NULL);
    if (!host) return;
    OPXNet* guest[3];
    OPXLobby h, g[3];
    opx_lobby_open(&h, host, "Ana", 3);
    for (int i = 0; i < 3; i++) {
        guest[i] = opx_net_join("127.0.0.1", opx_net_port(host));
        opx_lobby_open(&g[i], guest[i], i == 0 ? "Ben" : i == 1 ? "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9" : "Cy", 3);
        const double until = opx_platform_time() + 6;
        while (opx_platform_time() < until && g[i].me < 0 && !g[i].full) { listen(host, &h); for (int k = 0; k <= i; k++) listen(guest[k], &g[k]); }
    }
    CHECK(h.count == 3 && g[0].me == 1 && g[1].me == 2 && g[2].full && g[2].me == -1);
    CHECK(strcmp(h.players[1].name, "Ben") == 0 && strlen(h.players[2].name) == 22);   // whole letters
    opx_lobby_ready(&h, host, true);
    opx_lobby_ready(&g[0], guest[0], true);
    CHECK(!opx_lobby_all_ready(&h));
    opx_lobby_ready(&g[1], guest[1], true);
    double until = opx_platform_time() + 6;
    while (opx_platform_time() < until && !(opx_lobby_all_ready(&h) && opx_lobby_all_ready(&g[0]))) { listen(host, &h); for (int k = 0; k < 3; k++) listen(guest[k], &g[k]); }
    CHECK(opx_lobby_all_ready(&h) && opx_lobby_all_ready(&g[0]));
    opx_lobby_start(&g[0], guest[0]);
    CHECK(!g[0].started);   // not theirs to say
    opx_lobby_start(&h, host);
    until = opx_platform_time() + 6;
    while (opx_platform_time() < until && !(g[0].started && g[1].started)) { listen(host, &h); for (int k = 0; k < 3; k++) listen(guest[k], &g[k]); }
    CHECK(h.started && g[0].started && g[1].started && !g[2].started && g[0].seed == h.seed && g[1].seed == h.seed);
    // Nonsense from the other side is passed over
    const uint8_t bad[][6] = {{0xB3, 3, 200, 0, 0, 0}, {0xB3, 2, 1, 0, 0, 0}, {0xB3, 99, 0, 0, 0, 0}};
    for (int i = 0; i < 3; i++) for (size_t size = 0; size <= 6; size++) {
        OPXNetEvent e = {OPX_NET_DATA, 0, bad[i], size};
        opx_lobby_event(&h, host, &e);
        opx_lobby_event(&g[0], guest[0], &e);
    }
    CHECK(g[0].count == 3 && h.count == 3);
    for (int i = 0; i < 3; i++) opx_net_close(guest[i]);
    opx_net_close(host);
}

// ── Fingers and gamepads ──────────────────────────────────────────────────────

static void test_touch(void) {
    OPXTouch t = {.sinceTap = 9};
    const float dt = 1.0f / 60;
    #define STEP() opx_touch_update(&t, dt)
    opx_touch_point(&t, 1, vec2(100, 100), true); STEP(); CHECK(!t.tapped);
    opx_touch_point(&t, 1, vec2(102, 100), false); STEP(); CHECK(t.tapped && !t.doubleTapped);
    STEP(); CHECK(!t.tapped);
    opx_touch_point(&t, 2, vec2(104, 100), true); STEP();
    opx_touch_point(&t, 2, vec2(104, 100), false); STEP(); CHECK(t.tapped && t.doubleTapped);
    // Held, and no tap after it
    opx_touch_point(&t, 1, vec2(50, 50), true);
    int held = 0;
    for (int i = 0; i < 60; i++) { STEP(); held += t.held; }
    opx_touch_point(&t, 1, vec2(50, 50), false); STEP();
    CHECK(held == 1 && !t.tapped);
    STEP();
    // A swipe, with dragging on the way
    opx_touch_point(&t, 1, vec2(50, 50), true); STEP();
    opx_touch_point(&t, 1, vec2(90, 50), true); STEP(); CHECK(t.dragging && t.drag.x == 40);
    opx_touch_point(&t, 1, vec2(130, 50), false); STEP(); CHECK(t.swipe.x == 80 && !t.tapped);
    // Two fingers
    opx_touch_point(&t, 1, vec2(100, 100), true); opx_touch_point(&t, 2, vec2(200, 100), true); STEP(); CHECK(t.zoom == 1);
    opx_touch_point(&t, 1, vec2(50, 100), true); opx_touch_point(&t, 2, vec2(250, 100), true); STEP(); CHECK(fabsf(t.zoom - 2) < 0.01f && t.zoomAt.x == 150);
    opx_touch_point(&t, 1, vec2(50, 100), false); STEP(); opx_touch_point(&t, 2, vec2(250, 100), false); STEP(); CHECK(!t.tapped && t.swipe.x == 0);
    // The thumb on a stick is no gesture, and another finger still is
    OPXTouchStick stick = {0};
    const OPXRect left = {0, 0, 300, 600};
    opx_touch_point(&t, 7, vec2(100, 400), true);
    Vec2 go = opx_touch_stick(&t, &stick, left, 50); STEP(); CHECK(stick.on && go.x == 0);
    opx_touch_point(&t, 7, vec2(125, 400), true); opx_touch_point(&t, 8, vec2(500, 100), true);
    go = opx_touch_stick(&t, &stick, left, 50); STEP(); CHECK(fabsf(go.x - 0.5f) < 0.01f && !t.dragging);
    opx_touch_point(&t, 7, vec2(400, 400), true); opx_touch_point(&t, 8, vec2(500, 100), false);
    go = opx_touch_stick(&t, &stick, left, 50); STEP(); CHECK(fabsf(go.x - 1) < 0.01f && t.tapped);
    opx_touch_point(&t, 7, vec2(400, 400), false);
    go = opx_touch_stick(&t, &stick, left, 50); STEP(); CHECK(!stick.on && go.x == 0 && !t.tapped);
}

static void test_pads(void) {
    static OPXInput in[3];
    for (int i = 0; i < 3; i++) {
        opx_input_init(&in[i], NULL);
        CHECK(opx_input_parse_map(&in[i], "{\"actions\": {\"jump\": [\"Space\", \"Gamepad:A\"]}}"));
    }
    OPXRawInput raw = {0};
    raw.hasPad = raw.morePads[0].has = true;
    raw.morePads[0].buttons[GLFW_GAMEPAD_BUTTON_A] = true;
    CHECK(opx_input_pads(&raw) == 2);
    #define ALL() opx_input_update_device(&in[0], &raw, OPX_KEYBOARD_ONLY); opx_input_update_device(&in[1], &raw, 0); opx_input_update_device(&in[2], &raw, 1)
    ALL();
    CHECK(!opx_action_down(&in[0], "jump") && !opx_action_down(&in[1], "jump") && opx_action_down(&in[2], "jump"));
    raw.morePads[0].buttons[GLFW_GAMEPAD_BUTTON_A] = false;
    raw.keys[GLFW_KEY_SPACE] = true;
    ALL();
    CHECK(opx_action_down(&in[0], "jump") && !opx_action_down(&in[1], "jump") && !opx_action_down(&in[2], "jump"));
}

// ── Bags on the screen ────────────────────────────────────────────────────────

static OPXUIRenderer renderer;
static OPXSpriteRenderer sprites;
static OPXClayUI clay;
static OPXBagView view;
static OPXBag pack, chest;
static int clicked;
static bool outside;

static void frame(OPXUIInput in) {
    opx_uirender_begin(&renderer, 0, 800, 600, 1);
    opx_clay_ui_begin(&clay, &in, 800, 600, 1.0f / 60);
    opx_ui_keys(true);
    clicked = -1;
    OPX_UI_SCREEN(OPX_UI_TOP_LEFT) OPX_UI_ROW() {
        int c = opx_ui_bag(&view, "pack", &pack, 4);
        if (c >= 0) clicked = c;
        opx_ui_bag(&view, "chest", &chest, 0);
    }
    outside = opx_ui_bag_hand(&view);
    opx_clay_ui_end(&clay, 1.0f / 60);
}

static Vec2 cell_at(const char* id, int i) {
    const Clay_BoundingBox b = Clay_GetElementData(CLAY_SIDI(((Clay_String){.length = (int32_t)strlen(id), .chars = id}), (uint32_t)i + 1)).boundingBox;
    return vec2(b.x + b.width / 2, b.y + b.height / 2);
}

static void drag(Vec2 from, Vec2 to) {
    frame((OPXUIInput){.mouseX = from.x, .mouseY = from.y});
    frame((OPXUIInput){.mouseX = from.x, .mouseY = from.y, .mouseDown = true, .mouseClicked = true});
    frame((OPXUIInput){.mouseX = to.x, .mouseY = to.y, .mouseDown = true});
    frame((OPXUIInput){.mouseX = to.x, .mouseY = to.y, .mouseDown = true});
    frame((OPXUIInput){.mouseX = to.x, .mouseY = to.y, .mouseReleased = true});
}

static void test_bag_ui(void) {
    size_t size;
    FILE* f = fopen("resources/fonts/default.ttf", "rb");
    if (!f) { fprintf(stderr, "Run the tests from the engine folder\n"); exit(1); }
    fseek(f, 0, SEEK_END);
    size = (size_t)ftell(f);
    rewind(f);
    unsigned char* data = malloc(size);
    if (fread(data, 1, size, f) != size) exit(1);
    fclose(f);
    CHECK(opx_fonts_init(&renderer.fonts, 1024) && opx_fonts_add(&renderer.fonts, data, size) == 0);
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) renderer.mapped[i] = malloc(sizeof(OPXUIVertex) * OPX_UI_MAX_VERTICES);
    renderer.sprites = &sprites;
    CHECK(opx_clay_ui_init(&clay, &renderer, 800, 600));

    OPXItems items = {0};
    CHECK(opx_items_parse(&items, "{\"sword\": {\"w\": 1, \"h\": 2}, \"potion\": {\"stack\": 10}}"));
    pack = opx_bag_make(&items, 8);
    chest = opx_bag_make_grid(&items, 3, 3);
    opx_bag_add(&pack, "potion", 7);
    opx_bag_add(&pack, "sword", 1);
    frame((OPXUIInput){0});
    frame((OPXUIInput){0});
    drag(cell_at("pack", 0), cell_at("pack", 5));
    CHECK(pack.slots[0].count == 0 && pack.slots[5].count == 7 && !view.from);
    view.part = -1;   // half
    drag(cell_at("pack", 5), cell_at("chest", 0));
    view.part = 0;
    CHECK(pack.slots[5].count == 3 && opx_bag_count(&chest, "potion") == 4);
    drag(cell_at("pack", 1), cell_at("chest", 7));   // no room below
    CHECK(opx_bag_count(&pack, "sword") == 1);
    drag(cell_at("pack", 1), cell_at("chest", 4));
    CHECK(opx_bag_count(&pack, "sword") == 0 && opx_bag_slot_at(&chest, 7) == 4);
    drag(cell_at("chest", 7), cell_at("pack", 3));   // taken by its lower half
    CHECK(strcmp(pack.slots[3].id, "sword") == 0);
    drag(cell_at("pack", 3), cell_at("pack", 3));
    CHECK(clicked == 3 && pack.slots[3].count == 1);
    drag(cell_at("pack", 3), vec2(700, 500));
    CHECK(outside && view.lastFrom == &pack && view.lastSlot == 3 && pack.slots[3].count == 1);
    frame((OPXUIInput){0});
    CHECK(!outside);
    // With the keys: what is in the first cell goes to the next
    opx_bag_set(&pack, 0, &(OPXItem){.id = "potion", .count = 2});
    frame((OPXUIInput){.navDown = true});
    frame((OPXUIInput){.navAccept = true});
    CHECK(view.from != NULL);
    OPXBag* from = view.from;
    const int slot = view.slot;
    frame((OPXUIInput){.navRight = true});
    frame((OPXUIInput){.navAccept = true});
    CHECK(!view.from && from == &pack && pack.slots[slot].count == 0 && pack.slots[slot + 1].count == 2);

    opx_bag_free(&pack);
    opx_bag_free(&chest);
    opx_items_free(&items);
    opx_clay_ui_destroy(&clay);
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) free(renderer.mapped[i]);
    opx_fonts_destroy(&renderer.fonts);
}

// ── Console, editor and levels ────────────────────────────────────────────────

static int words;
static char second[32];
static void count_words(OpxiumEngine* e, int count, const char** w, void* data) { (void)e; (void)data; words = count; snprintf(second, sizeof(second), "%s", count > 1 ? w[1] : ""); }
static void nothing(const OPXSpawnContext* c) { (void)c; }

static void test_console(OpxiumEngine* e) {
    CHECK(opx_command(e, "say", "", count_words, NULL));
    CHECK(opx_command_run(e, "  say \"two words\" 3") && words == 3 && strcmp(second, "two words") == 0);
    CHECK(opx_command_run(e, "") && !opx_command_run(e, "nonsense"));
    static float armour = 1;
    opx_tune(e, "armour", &armour, 0, 2);
    CHECK(opx_command_run(e, "set armour 1.5") && armour == 1.5f);
    CHECK(opx_command_run(e, "speed 0.5") && e->timeScale == 0.5f);
    opx_command(e, "help", "", count_words, NULL);   // a game's own goes before the engine's
    words = 0;
    CHECK(opx_command_run(e, "help") && words == 1);
    for (int i = 0; i < 200; i++) opx_console_print(e, "%0300d", i);
}

static void test_check(OpxiumEngine* e) {
    static const OPXLevel GOOD = {.rows = {"#.o", "###"}, .legend = {{'#', .tile = 1}, {'o', .spawn = "coin"}}};
    static const OPXLevel BAD = {.rows = {"#?o", "#!#"}, .legend = {{'#', .tile = 1}, {'o', .spawn = "ghost"}, {'#', .tile = 2}}};
    static const OPXLevel GONE = {.file = "gone.txt", .legend = {{'#', .tile = 1}}};
    opx_scene_register(e, "coin", nothing, NULL);
    opx_level_register(e, "good", &GOOD, NULL);
    CHECK(opx_levels_check(e) == 0);
    opx_level_register(e, "bad", &BAD, NULL);
    CHECK(opx_levels_check(e) == 4);   // ? and !, the ghost, # twice
    opx_level_register(e, "gone", &GONE, NULL);
    CHECK(opx_levels_check(e) == 5);
}

static char symbol(const OpxiumEngine* e, int x, int y) { return e->editor.rows[y * e->editor.w + x]; }

static void test_editor(OpxiumEngine* e, const char* root) {
    static const OPXLevel LEVEL = {.rows = {"....", "....", "####"}, .legend = {{'#', .tile = 1, .top = 2, .flags = OPX_TILE_BLOCKED}, {'o', .spawn = "coin"}}};
    opx_level_register(e, "edited", &LEVEL, NULL);
    snprintf(e->project.root, sizeof(e->project.root), "%s", root);
    CHECK(opx_level_build(&e->scene, "edited", &LEVEL, NULL, 16, 0, NULL));
    e->sceneLoaded = true;
    e->config.debugView = true;
    e->camera = opx_camera_default();
    e->camera.position = vec2(32, 24);
    e->camera.viewW = 400;
    e->camera.viewH = 300;
    opx_editor_open(e, true);
    CHECK(opx_editor_is_open(e) && e->editor.w == 4 && e->editor.h == 3 && e->editor.symbol == '#');
    #define AT(x, y) e->input.mouse = opx_camera_world_to_screen(&e->camera, vec3((x) * 16.0f + 8, (y) * 16.0f + 8, 0))
    #define KEYS(...) do { memset(&e->rawInput, 0, sizeof(e->rawInput)); __VA_ARGS__; opx_editor_update(e); } while (0)
    AT(0, 1); KEYS(e->rawInput.mouse[0] = true);
    AT(3, 1); KEYS(e->rawInput.mouse[0] = true);   // the mouse skipped two
    KEYS((void)0);
    CHECK(symbol(e, 1, 1) == '#' && symbol(e, 3, 1) == '#' && symbol(e, 0, 0) == '.');
    CHECK(opx_tilemap_at(&e->scene.map, 2, 1)->id == 2 && opx_tilemap_at(&e->scene.map, 2, 2)->id == 1);   // the grass moved up
    CHECK(opx_tilemap_is_blocked(&e->scene.map, 2, 1));
    KEYS(e->rawInput.keys[GLFW_KEY_LEFT_CONTROL] = e->rawInput.keys[GLFW_KEY_Z] = true);
    CHECK(symbol(e, 1, 1) == '.' && symbol(e, 3, 1) == '.' && opx_tilemap_at(&e->scene.map, 2, 2)->id == 2);   // one stroke, one undo
    KEYS((void)0);
    KEYS(e->rawInput.keys[GLFW_KEY_LEFT_CONTROL] = e->rawInput.keys[GLFW_KEY_Y] = true);
    CHECK(symbol(e, 1, 1) == '#');
    KEYS((void)0);
    AT(1, 1); KEYS(e->rawInput.mouse[1] = true); KEYS((void)0);
    CHECK(symbol(e, 1, 1) == '.');
    e->editor.symbol = 'o';
    AT(0, 0); KEYS(e->rawInput.keys[GLFW_KEY_F] = true); KEYS((void)0);
    CHECK(symbol(e, 3, 0) == 'o' && symbol(e, 1, 1) == 'o' && symbol(e, 0, 1) == '#');
    AT(0, 2); KEYS(e->rawInput.keys[GLFW_KEY_LEFT_ALT] = true; e->rawInput.mouse[0] = true); KEYS((void)0);
    CHECK(e->editor.symbol == '#' && symbol(e, 0, 2) == '#');
    AT(0, 0); KEYS(e->rawInput.keys[GLFW_KEY_LEFT_SHIFT] = e->rawInput.mouse[0] = true);
    AT(1, 1); KEYS(e->rawInput.keys[GLFW_KEY_LEFT_SHIFT] = e->rawInput.mouse[0] = true); KEYS((void)0);
    CHECK(symbol(e, 0, 0) == '#' && symbol(e, 1, 1) == '#' && symbol(e, 2, 0) == 'o');
    CHECK(opx_editor_save(e) && reads(&e->project, OPX_DIR_SCENES, "edited.txt", "##oo\n##.#\n####\n") == (symbol(e, 2, 1) == '.'));
    opx_editor_open(e, false);
    CHECK(strcmp(e->pendingScene, "edited") == 0 && opx_level_find(e, "edited")->edited != NULL);   // played as it was left
    opx_scene_free(&e->scene, NULL);
    opx_editor_free(e);
}

int main(void) {
    char root[OPX_PATH_MAX];
    if (!make_temp_dir(root, sizeof(root), "opxium-extras")) { perror("temporary folder"); return 1; }
    test_mods(root);
    test_cloud(root);
    test_timers();
    test_chunks();
    test_parallel();
    test_lobby();
    test_touch();
    test_pads();
    test_bag_ui();
    OpxiumEngine* engine = calloc(1, sizeof(OpxiumEngine));
    test_console(engine);
    test_check(engine);
    test_editor(engine, root);
    free(engine);
    opx_jobs_stop();
    remove_temp_dir(root);
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("All tests passed\n");
    return 0;
}
