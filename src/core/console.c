#include "opxium/console.h"
#include "opxium/engine.h"
#include "opxium/memory.h"
#include "opxium/shortcuts.h"
#include "opxium/widgets.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void opx_console_print(OpxiumEngine* engine, const char* format, ...) {
    OPXConsole* c = &engine->console;
    va_list args;
    va_start(args, format);
    vsnprintf(c->lines[c->lineCount++ % OPX_CONSOLE_LINES], sizeof(c->lines[0]), format, args);
    va_end(args);
}

// ── The engine's own ──────────────────────────────────────────────────────────

static void help(OpxiumEngine* e, int n, const char** w, void* d) {
    (void)n; (void)w; (void)d;
    for (int i = 0; i < e->console.commandCount; i++) opx_console_print(e, "%s   %s", e->console.commands[i].name, e->console.commands[i].help);
}
static void level(OpxiumEngine* e, int n, const char** w, void* d) {
    (void)d;
    if (n < 2) opx_console_print(e, "This is %s", e->sceneLoaded ? e->scene.name : "no level");
    else opx_scene_change(e, w[1]);
}
static void levels(OpxiumEngine* e, int n, const char** w, void* d) {
    (void)n; (void)w; (void)d;
    for (int i = 0; i < e->levelCount; i++) opx_console_print(e, "%s", e->levels[i].name);
    opx_console_print(e, "and the files in scenes/");
}
static void set(OpxiumEngine* e, int n, const char** w, void* d) {
    (void)d;
    for (int i = 0; i < e->debug.tuneCount; i++) {
        if (n > 1 && strcmp(e->debug.tunes[i].name, w[1]) != 0) continue;
        if (n > 2) *e->debug.tunes[i].value = (float)atof(w[2]);
        opx_console_print(e, "%s = %g", e->debug.tunes[i].name, (double)*e->debug.tunes[i].value);
        if (n > 1) return;
    }
    if (n > 1) opx_console_print(e, "There is no %s; `set` alone lists them (see opx_tune)", w[1]);
}
static void speed(OpxiumEngine* e, int n, const char** w, void* d) {
    (void)d;
    if (n > 1) e->timeScale = (float)atof(w[1]);
    opx_console_print(e, "speed %g", (double)e->timeScale);
}
static void memory(OpxiumEngine* e, int n, const char** w, void* d) {
    (void)n; (void)w; (void)d;
    const OPXPictureMemory m = opx_picture_memory(e);
    opx_console_print(e, "%d pictures, %.1f MB, %.1f MB of it in atlas pages. The largest:", m.pictures, (double)m.bytes / 1048576.0, (double)m.pages / 1048576.0);
    for (int i = 0; i < m.largestCount; i++) opx_console_print(e, "%6.2f MB  %d x %d  %s", (double)m.largest[i].bytes / 1048576.0, m.largest[i].width, m.largest[i].height, m.largest[i].name);
}
static void entities(OpxiumEngine* e, int n, const char** w, void* d) {
    (void)n; (void)w; (void)d;
    opx_debug_open(e, true);
    e->debug.entities = true;
}
static void quit(OpxiumEngine* e, int n, const char** w, void* d) { (void)n; (void)w; (void)d; opxium_engine_request_quit(e); }

static void add_own(OpxiumEngine* engine) {
    static const struct { const char* name; const char* help; OPXCommandFn fn; } OWN[] = {
        {"help", "", help}, {"level", "[name]: go to a level", level}, {"levels", "", levels}, {"set", "[name] [number]: the sliders of F3", set},
        {"speed", "[number]: of the game's time", speed}, {"memory", "what the pictures take", memory}, {"entities", "a list of them", entities}, {"quit", "", quit}};
    for (size_t i = 0; i < sizeof(OWN) / sizeof(OWN[0]); i++) {
        bool there = false;
        for (int k = 0; k < engine->console.commandCount; k++) there = there || strcmp(engine->console.commands[k].name, OWN[i].name) == 0;
        if (!there) opx_command(engine, OWN[i].name, OWN[i].help, OWN[i].fn, NULL);
    }
}

// ── Commands ──────────────────────────────────────────────────────────────────

bool opx_command(OpxiumEngine* engine, const char* name, const char* helpText, OPXCommandFn fn, void* data) {
    OPXConsole* c = &engine->console;
    int i = 0;
    while (i < c->commandCount && strcmp(c->commands[i].name, name) != 0) i++;
    if (i == OPX_MAX_COMMANDS || !fn) return false;
    if (i == c->commandCount) c->commandCount++;
    c->commands[i].name = name;
    c->commands[i].help = helpText ? helpText : "";
    c->commands[i].fn   = fn;
    c->commands[i].data = data;
    return true;
}

bool opx_command_run(OpxiumEngine* engine, const char* line) {
    add_own(engine);
    char copy[512];
    const char* words[16];
    int count = 0;
    snprintf(copy, sizeof(copy), "%s", line);
    for (char* p = copy; *p && count < 16;) {
        while (*p == ' ') p++;
        if (!*p) break;
        const char end = *p == '"' ? *p++ : ' ';
        words[count++] = p;
        while (*p && *p != end) p++;
        if (*p) *p++ = '\0';
    }
    if (count == 0) return true;
    const OPXConsole* c = &engine->console;
    for (int i = 0; i < c->commandCount; i++)
        if (strcmp(c->commands[i].name, words[0]) == 0) { c->commands[i].fn(engine, count, words, c->commands[i].data); return true; }
    opx_console_print(engine, "There is no %s; `help` lists what there is", words[0]);
    return false;
}

// ── On screen ─────────────────────────────────────────────────────────────────

void opx_console_open(OpxiumEngine* engine, bool open) {
    OPXConsole* c = &engine->console;
    c->open = open;
    c->field.text[0] = '\0';
    c->looking = c->typedCount;
    if (open) opx_input_text_begin(&engine->input, &c->field);
    else if (engine->input.textField == &c->field) opx_input_text_end(&engine->input);
}

void opx_console_update(OpxiumEngine* engine) {
    OPXConsole* c = &engine->console;
    const bool* keys = engine->rawInput.keys;
    if (!engine->config.debugView) return;
    const bool f4 = keys[GLFW_KEY_F4], up = keys[GLFW_KEY_UP], down = keys[GLFW_KEY_DOWN];
    if (f4 && !c->f4 && (c->open || !engine->input.textField)) opx_console_open(engine, !c->open);
    if (c->open && engine->input.textField != &c->field) {
        if (c->field.state == OPX_TEXT_SUBMITTED) {
            char line[OPX_TEXT_FIELD_MAX];
            snprintf(line, sizeof(line), "%s", c->field.text);
            if (line[0]) {
                snprintf(c->typed[c->typedCount++ % 16], sizeof(c->typed[0]), "%s", line);
                opx_console_print(engine, "> %s", line);
                opx_command_run(engine, line);
            }
            opx_console_open(engine, true);
        } else opx_console_open(engine, false);   // Escape
    }
    if (c->open && ((up && !c->up) || (down && !c->down))) {
        const int to = c->looking + (up ? -1 : 1);
        if (to >= 0 && to >= c->typedCount - 16 && to < c->typedCount) snprintf(c->field.text, sizeof(c->field.text), "%s", c->typed[(c->looking = to) % 16]);
        else if (to >= c->typedCount) { c->looking = c->typedCount; c->field.text[0] = '\0'; }
    }
    c->f4 = f4; c->up = up; c->down = down;
}

void opx_console_ui(OpxiumEngine* engine) {
    OPXConsole* c = &engine->console;
    if (!c->open) return;
    OPXUITheme* theme = opx_ui_theme();
    const OPXUITheme before = *theme;
    *theme = opx_ui_theme_dark();
    theme->textSize = 14; theme->smallSize = 13; theme->padding = 10; theme->gap = 4;
    OPX_UI_SCREEN_PANEL(OPX_UI_BOTTOM_LEFT) {
        for (int i = c->lineCount > 14 ? c->lineCount - 14 : 0; i < c->lineCount; i++) opx_ui_small("%s", c->lines[i % OPX_CONSOLE_LINES]);
        opx_ui_text("> %s_   ", c->field.text);
        opx_ui_small("Enter does it, Escape closes, up and down for what you typed before");
    }
    *theme = before;
}
