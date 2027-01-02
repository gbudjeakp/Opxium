#include "opxium/debug.h"
#include "opxium/engine.h"
#include "opxium/memory.h"
#include "opxium/shortcuts.h"
#include "opxium/widgets.h"
#include "../physics/physics_internal.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void opx_tune(OpxiumEngine* engine, const char* name, float* value, float min, float max) {
    OPXDebug* d = &engine->debug;
    if (!name || !value) return;
    int i = 0;
    while (i < d->tuneCount && strncmp(d->tunes[i].name, name, sizeof(d->tunes[i].name) - 1) != 0) i++;
    if (i == OPX_MAX_TUNES) {
        fprintf(stderr, "[Opxium Debug] No slider for %s: there are %d already\n", name, OPX_MAX_TUNES);
        return;
    }
    if (i == d->tuneCount) d->tuneCount++;
    snprintf(d->tunes[i].name, sizeof(d->tunes[i].name), "%s", name);
    d->tunes[i].value = value;
    d->tunes[i].min   = min;
    d->tunes[i].max   = max;
    d->tunes[i].start = *value;
}

bool opx_debug_is_open(const OpxiumEngine* engine) { return engine->debug.open; }

void opx_debug_open(OpxiumEngine* engine, bool open) {
    OPXDebug* d = &engine->debug;
    d->open = open;
    if (!open) { d->stopped = d->step = false; d->speed = 1; }   // the game goes on as it was
}

void opx_debug_line(OpxiumEngine* engine, Vec2 from, Vec2 to, uint32_t color) {
    OPXDebug* d = &engine->debug;
    if (!d->open || d->lineCount == OPX_DEBUG_MOST) return;
    if (!d->lines && !(d->lines = malloc(sizeof(*d->lines) * OPX_DEBUG_MOST))) return;
    d->lines[d->lineCount].a = from;
    d->lines[d->lineCount].b = to;
    d->lines[d->lineCount++].color = color;
}

void opx_debug_box(OpxiumEngine* engine, OPXRect r, uint32_t color) {
    const Vec2 c[4] = {vec2(r.x, r.y), vec2(r.x + r.w, r.y), vec2(r.x + r.w, r.y + r.h), vec2(r.x, r.y + r.h)};
    for (int i = 0; i < 4; i++) opx_debug_line(engine, c[i], c[(i + 1) % 4], color);
}

void opx_debug_circle(OpxiumEngine* engine, Vec2 at, float radius, uint32_t color) {
    enum { SIDES = 20 };
    for (int i = 0; i < SIDES; i++)
        opx_debug_line(engine, vec2_add(at, vec2_scale(vec2_from_angle((float)i * OPX_TAU / SIDES), radius)),
                       vec2_add(at, vec2_scale(vec2_from_angle((float)(i + 1) * OPX_TAU / SIDES), radius)), color);
}

void opx_debug_path(OpxiumEngine* engine, const Vec2* points, int count, uint32_t color) {
    for (int i = 0; i + 1 < count; i++) opx_debug_line(engine, points[i], points[i + 1], color);
}

void opx_debug_text(OpxiumEngine* engine, Vec3 at, const char* format, ...) {
    OPXDebug* d = &engine->debug;
    if (!d->open || d->wordCount == OPX_DEBUG_MOST) return;
    if (!d->words && !(d->words = malloc(sizeof(*d->words) * OPX_DEBUG_MOST))) return;
    va_list args;
    va_start(args, format);
    vsnprintf(d->words[d->wordCount].text, sizeof(d->words[0].text), format, args);
    va_end(args);
    d->words[d->wordCount++].at = at;
}

// ── Each frame ────────────────────────────────────────────────────────────────

void opx_debug_update(OpxiumEngine* engine) {
    OPXDebug* d = &engine->debug;
    if (!engine->config.debugView) return;
    const bool down = !engine->input.textField && glfwGetKey(engine->window.handle, GLFW_KEY_F3) == GLFW_PRESS;
    if (down && !d->keyWasDown) opx_debug_open(engine, !d->open);
    d->keyWasDown = down;
    d->frames[d->next] = engine->stats.busy;
    d->next = (d->next + 1) % OPX_DEBUG_FRAMES;
}

float opx_debug_time(OpxiumEngine* engine, float dt) {
    OPXDebug* d = &engine->debug;
    if (engine->editor.open) return 0;
    if (!d->open) return dt;
    if (!d->stopped) return dt * d->speed;
    if (!d->step) return 0;
    d->step = false;
    return engine->config.fixedTimestep > 0 ? engine->config.fixedTimestep : 1.0f / 60.0f;   // one step of everything
}

// opx_draw_line at a height
static void line_at(OpxiumEngine* engine, Vec2 a, Vec2 b, float z, uint32_t color) {
    const Vec2 from = opx_world_to_screen(engine, vec3(a.x, a.y, z)), to = opx_world_to_screen(engine, vec3(b.x, b.y, z));
    OPXSpriteDraw s = opx_sprite(engine->sprites.whiteTexture, from.x, from.y);
    s.size     = vec2(vec2_dist(from, to), 1);
    s.origin   = vec2(0, 0.5f);
    s.rotation = vec2_angle(vec2_sub(to, from));
    for (int i = 0; i < 3; i++) s.color[i] = (uint8_t)(color >> (16 - i * 8));
    s.layer    = OPX_LAYER_OVERLAY;
    s.depth    = 1e9f;
    opx_sprite_draw(&engine->sprites, &s);
}

static void draw_tiles(OpxiumEngine* engine) {
    const OPXTilemap* map = engine->camera.ground ? engine->camera.ground : opx_scene_map(engine);
    if (!map) return;
    static const struct { uint8_t flag; uint32_t color; } SHOWN[] = {
        {OPX_TILE_HAZARD, 0xFF9030}, {OPX_TILE_BLOCKED, 0xFF4060}, {OPX_TILE_ONEWAY, 0x40D0FF}, {OPX_TILE_LADDER, 0x60E060}};
    int x0, y0, x1, y1;
    opx_tilemap_visible_range(map, &engine->camera, &x0, &y0, &x1, &y1);
    if ((x1 - x0) * (y1 - y0) > 10000) return;   // zoomed out so far that it would be a blur
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            const OPXTile* t = opx_tilemap_at(map, x, y);
            for (size_t i = 0; t && i < sizeof(SHOWN) / sizeof(SHOWN[0]); i++) {
                if (!(t->flags & SHOWN[i].flag)) continue;
                const OPXRect r = opx_tilemap_tile_rect(map, (OPXTileCoord){x, y});
                const float in = r.w * 0.06f;
                const Vec2 c[4] = {vec2(r.x + in, r.y + in), vec2(r.x + r.w - in, r.y + in), vec2(r.x + r.w - in, r.y + r.h - in), vec2(r.x + in, r.y + r.h - in)};
                for (int k = 0; k < 4; k++) line_at(engine, c[k], c[(k + 1) % 4], t->height, SHOWN[i].color);
                break;
            }
        }
}

static void draw_bodies(OpxiumEngine* engine) {
    const OPXPhysicsWorld* w = &engine->physics;
    for (uint32_t i = 0; i < w->colliderCount; i++) {
        const OPXCollider* c = &w->colliders[i];
        if (!c->active || c->body >= w->bodyCount || !w->bodies[c->body].active) continue;
        const OPXRigidBody* b = &w->bodies[c->body];
        const uint32_t color = c->isTrigger ? 0xFFE050 : b->isStatic ? 0x8090B0 : b->asleep ? 0x508050 : 0x60FF80;
        const OPXWorldShape shape = opx_world_shape(b, c);
        const Vec2 at = vec2(shape.centre.x, shape.centre.y);
        if (shape.kind == OPX_SHAPE_SPHERE3) {
            opx_debug_circle(engine, at, shape.radius, color);
        } else if (shape.kind == OPX_SHAPE_BOX3) {   // turned as it is
            const Vec2 x = vec2(shape.axis[0].x * shape.half[0], shape.axis[0].y * shape.half[0]);
            const Vec2 y = vec2(shape.axis[1].x * shape.half[1], shape.axis[1].y * shape.half[1]);
            const Vec2 p[5] = {vec2_add(vec2_add(at, x), y), vec2_add(vec2_sub(at, x), y), vec2_sub(vec2_sub(at, x), y),
                               vec2_sub(vec2_add(at, x), y), vec2_add(vec2_add(at, x), y)};
            opx_debug_path(engine, p, 5, color);
        } else {
            const OPXBounds box = opx_world_shape_bounds(&shape);
            opx_debug_box(engine, (OPXRect){box.min.x, box.min.y, box.max.x - box.min.x, box.max.y - box.min.y}, color);
        }
    }
}

void opx_debug_draw(OpxiumEngine* engine) {
    OPXDebug* d = &engine->debug;
    if (!d->open) return;
    if (!d->hideTiles) draw_tiles(engine);
    if (!d->hideBodies) draw_bodies(engine);
    for (int i = 0; i < d->lineCount; i++) opx_draw_line(engine, d->lines[i].a, d->lines[i].b, d->lines[i].color, 1.5f, OPX_LAYER_OVERLAY);
}

void opx_debug_words(OpxiumEngine* engine) {
    OPXDebug* d = &engine->debug;
    for (int i = 0; d->open && i < d->wordCount; i++) {
        const Vec2 at = opx_camera_world_to_screen(&engine->camera, d->words[i].at);
        const char* text = d->words[i].text;
        const int length = (int)strlen(text);
        const float w = opx_uirender_text_width(&engine->uiRenderer, text, length, 13);
        opx_uirender_rect(&engine->uiRenderer, at.x - w * 0.5f - 3, at.y - 16, w + 6, 17, 10, 12, 20, 180);
        opx_uirender_text(&engine->uiRenderer, roundf(at.x - w * 0.5f), roundf(at.y - 14), 13, text, length, 255, 255, 255, 255);
    }
    d->lineCount = d->wordCount = 0;
}

static void graph(const OPXDebug* d) {
    const float HIGH = 48, FULL = 1000.0f / 60.0f;   // the top is all the time a frame has at 60 a second
    CLAY_AUTO_ID({.layout = {.sizing = {CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(HIGH)}, .childGap = 1, .childAlignment = {.y = CLAY_ALIGN_Y_BOTTOM}},
                  .backgroundColor = {0, 0, 0, 90}}) {
        for (int i = 0; i < OPX_DEBUG_FRAMES; i++) {
            const float ms = d->frames[(d->next + i) % OPX_DEBUG_FRAMES];
            CLAY_AUTO_ID({.layout = {.sizing = {CLAY_SIZING_FIXED(2), CLAY_SIZING_FIXED(fmaxf(1, fminf(ms / FULL, 1) * HIGH))}},
                          .backgroundColor = ms > FULL ? OPX_UI_HEX(0xE5484D) : ms > FULL * 0.5f ? OPX_UI_HEX(0xF2B53C) : OPX_UI_HEX(0x46C37B)}) {}
        }
    }
}

void opx_debug_component(OpxiumEngine* engine, uint8_t component, const char* name, OPXShowFn show) {
    if (component >= 64) return;
    snprintf(engine->debug.components[component].name, sizeof(engine->debug.components[0].name), "%s", name);
    engine->debug.components[component].show = show;
}

static void what_it_has(const OPXDebug* d, uint64_t mask, char* out, size_t size) {
    size_t used = 0;
    out[0] = '\0';
    for (int i = 0; i < 64 && used < size; i++) {
        if (!(mask >> i & 1)) continue;
        if (d->components[i].name[0]) used += (size_t)snprintf(out + used, size - used, "%s%s", used ? ", " : "", d->components[i].name);
        else used += (size_t)snprintf(out + used, size - used, "%scomponent %d", used ? ", " : "", i);
    }
}

static void entities(OpxiumEngine* engine) {
    OPXDebug* d = &engine->debug;
    OPXWorld* w = &engine->ecs;
    enum { MOST = 200 };
    OPX_UI_SCREEN_PANEL(OPX_UI_BOTTOM_RIGHT) {
        opx_ui_text("%u entities%s", w->entityCount, w->entityCount > MOST ? ", the first 200" : "");
        OPX_UI_SCROLL(200) for (uint32_t i = 0, shown = 0; i < w->entities.count && shown < MOST; i++) {
            const OPXEntity e = w->entities.items[i];
            if (e == OPX_INVALID_ENTITY) continue;
            char has[160], label[200];
            shown++;
            what_it_has(d, w->componentMask[e], has, sizeof(has));
            snprintf(label, sizeof(label), "%u  %s##entity%u", e, has, e);
            if (opx_ui_list_item(label, d->chosen == e + 1)) d->chosen = d->chosen == e + 1 ? 0 : e + 1;
        }
        if (d->chosen && opx_entity_alive(w, d->chosen - 1))
            for (int i = 0; i < 64; i++) {
                const void* data = w->componentMask[d->chosen - 1] >> i & 1 ? opx_component_get(w, d->chosen - 1, (OPXComponentID)i) : NULL;
                if (!data) continue;
                char text[200] = "(no function shows it: opx_debug_component)";
                if (d->components[i].show) d->components[i].show(data, text, sizeof(text));
                opx_ui_small("%s: %s", d->components[i].name[0] ? d->components[i].name : "component", text);
            }
    }
}

static void sliders(OPXDebug* d) {
    char heading[48] = "";
    for (int i = 0; i < d->tuneCount; i++) {
        const char* slash = strchr(d->tunes[i].name, '/');
        const int length = slash ? (int)(slash - d->tunes[i].name) : 0;
        if (slash && ((int)strlen(heading) != length || strncmp(heading, d->tunes[i].name, (size_t)length) != 0)) {
            snprintf(heading, sizeof(heading), "%.*s", length, d->tunes[i].name);
            opx_ui_small("%s", heading);
        }
        char label[72];
        snprintf(label, sizeof(label), "%s##tune%d", slash ? slash + 1 : d->tunes[i].name, i);
        opx_ui_slider(label, d->tunes[i].value, d->tunes[i].min, d->tunes[i].max);
    }
    if (d->tuneCount == 0) return;
    OPX_UI_ROW() {
        if (opx_ui_button("Print them##debug"))
            for (int i = 0; i < d->tuneCount; i++) printf("[Opxium Tune] %s = %g\n", d->tunes[i].name, (double)*d->tunes[i].value);
        if (opx_ui_button("As it was##debug"))
            for (int i = 0; i < d->tuneCount; i++) *d->tunes[i].value = d->tunes[i].start;
    }
}

void opx_debug_ui(OpxiumEngine* engine) {
    OPXDebug* d = &engine->debug;
    if (!d->open) return;
    const OPXFrameStats* s = &engine->stats;
    // Small, whatever the game's theme is
    OPXUITheme* theme = opx_ui_theme();
    const OPXUITheme before = *theme;
    *theme = opx_ui_theme_dark();
    theme->smallSize = 13; theme->textSize = 14; theme->controlHeight = 26; theme->padding = 10; theme->gap = 5; theme->controlWidth = 200;
    OPX_UI_SCREEN_PANEL(OPX_UI_TOP_RIGHT) {
        opx_ui_text("%.1f ms of work, %.0f frames a second", (double)s->busy, s->frame > 0 ? 1000.0 / (double)s->frame : 0);
        graph(d);
        opx_ui_small("update %.2f  fixed %.2f (%d)  draw %.2f  ui %.2f  record %.2f", (double)s->update, (double)s->fixed, s->fixedSteps,
                     (double)s->draw, (double)s->ui, (double)s->record);
        opx_ui_small("%u sprites (%u off screen), %u tiles, %u draw calls", s->sprites, s->spritesCulled, s->tiles, s->drawCalls);
        opx_ui_small("%u entities, %u bodies, %d pictures, %u atlas pages", engine->ecs.entityCount, engine->physics.bodyCount, engine->artCount, s->atlasPages);
        const OPXPictureMemory memory = opx_picture_memory(engine);
        opx_ui_small("pictures %.1f MB", (double)memory.bytes / 1048576.0);
        const Vec2 mouse = opx_mouse_world(engine);
        const OPXTileCoord tile = opx_mouse_tile(engine);
        opx_ui_small("mouse: %.0f, %.0f   tile %d, %d", (double)mouse.x, (double)mouse.y, tile.x, tile.y);
        bool tiles = !d->hideTiles, bodies = !d->hideBodies;
        if (opx_ui_checkbox("Solid tiles##debug", &tiles)) d->hideTiles = !tiles;
        if (opx_ui_checkbox("Physics bodies##debug", &bodies)) d->hideBodies = !bodies;
        OPX_UI_ROW() {
            if (opx_ui_button("Entities##debug")) d->entities = !d->entities;
            if (opx_ui_button("Console F4##debug")) opx_console_open(engine, !engine->console.open);
            if (opx_ui_button("Editor F2##debug")) opx_editor_open(engine, !engine->editor.open);
        }
        OPX_UI_ROW() {
            if (opx_ui_button(d->stopped ? "Go on##debug" : "Stop##debug")) d->stopped = !d->stopped;
            opx_ui_enabled(d->stopped);
            if (opx_ui_button("One frame##debug")) d->step = true;
            opx_ui_enabled(true);
            if (opx_ui_button(d->speed < 1 ? "Full speed##debug" : "Slow##debug")) d->speed = d->speed < 1 ? 1.0f : 0.2f;
        }
        if (d->tuneCount > 4) OPX_UI_SCROLL(260) sliders(d);
        else sliders(d);
    }
    if (d->entities) entities(engine);
    *theme = before;
}

void opx_debug_free(OpxiumEngine* engine) {
    free(engine->debug.lines);
    free(engine->debug.words);
    memset(&engine->debug, 0, sizeof(engine->debug));
}
