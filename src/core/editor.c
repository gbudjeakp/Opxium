#include "opxium/editor.h"
#include "opxium/engine.h"
#include "opxium/level.h"
#include "opxium/shortcuts.h"
#include "opxium/widgets.h"
#include "platform.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static OPXLevelEntry* entry_of(OpxiumEngine* engine) { return (OPXLevelEntry*)opx_level_find(engine, engine->editor.scene); }

bool opx_editor_is_open(const OpxiumEngine* engine) { return engine->editor.open; }

// ── Changing ──────────────────────────────────────────────────────────────────

static void put(OpxiumEngine* engine, int x, int y, char symbol, OPXTile tile) {
    OPXEditor* e = &engine->editor;
    OPXTilemap* map = &engine->scene.map;
    if (!e->symbols) { opx_tilemap_set(map, x, y, tile); return; }
    e->rows[y * e->w + x] = symbol;
    const OPXLevel* level = entry_of(engine)->level;
    opx_level_place(level, e->rows, e->w, e->h, map, x, y);
    if (y + 1 < e->h) opx_level_place(level, e->rows, e->w, e->h, map, x, y + 1);   // grass or dirt, by what is above it
}

static void change(OpxiumEngine* engine, int x, int y, bool erase) {
    OPXEditor* e = &engine->editor;
    if (x < 0 || y < 0 || x >= e->w || y >= e->h) return;
    OPXEdit edit = {.x = x, .y = y, .stroke = e->stroke};
    if (e->symbols) {
        edit.was = e->rows[y * e->w + x];
        edit.now = erase ? '.' : e->symbol;
        if (edit.was == edit.now) return;
    } else {
        edit.tileWas = *opx_tilemap_at(&engine->scene.map, x, y);
        edit.tileNow = erase ? (OPXTile){.id = OPX_TILE_NONE} : e->tile;
        if (edit.tileWas.id == edit.tileNow.id && edit.tileWas.height == edit.tileNow.height && edit.tileWas.flags == edit.tileNow.flags) return;
    }
    if (e->done == e->editCapacity) {
        const int bigger = e->editCapacity ? e->editCapacity * 2 : 256;
        OPXEdit* grown = realloc(e->edits, sizeof(OPXEdit) * (size_t)bigger);
        if (!grown) return;
        e->edits = grown;
        e->editCapacity = bigger;
    }
    e->edits[e->done++] = edit;
    e->editCount = e->done;
    e->changed = e->unsaved = true;
    put(engine, x, y, edit.now, edit.tileNow);
}

static void undo(OpxiumEngine* engine, bool again) {
    OPXEditor* e = &engine->editor;
    if (again ? e->done == e->editCount : e->done == 0) return;
    const int stroke = e->edits[again ? e->done : e->done - 1].stroke;
    while (again ? e->done < e->editCount && e->edits[e->done].stroke == stroke : e->done > 0 && e->edits[e->done - 1].stroke == stroke) {
        const OPXEdit* d = again ? &e->edits[e->done++] : &e->edits[--e->done];
        put(engine, d->x, d->y, again ? d->now : d->was, again ? d->tileNow : d->tileWas);
    }
    e->changed = e->unsaved = true;
}

static bool alike(const OpxiumEngine* engine, int a, int b) {
    const OPXEditor* e = &engine->editor;
    if (e->symbols) return e->rows[a] == e->rows[b];
    const OPXTile* t = engine->scene.map.tiles;
    return t[a].id == t[b].id && t[a].height == t[b].height && t[a].flags == t[b].flags;
}

static void fill(OpxiumEngine* engine, int x, int y) {
    OPXEditor* e = &engine->editor;
    const int all = e->w * e->h;
    int* list = malloc(sizeof(int) * (size_t)all);
    bool* seen = calloc((size_t)all, 1);
    int count = 0;
    if (list && seen) {
        list[count++] = y * e->w + x;
        seen[list[0]] = true;
        for (int i = 0; i < count; i++) {   // all of them are found before any is changed
            const int cx = list[i] % e->w, cy = list[i] / e->w;
            const int next[4][2] = {{cx + 1, cy}, {cx - 1, cy}, {cx, cy + 1}, {cx, cy - 1}};
            for (int k = 0; k < 4; k++) {
                const int at = next[k][1] * e->w + next[k][0];
                if (next[k][0] < 0 || next[k][1] < 0 || next[k][0] >= e->w || next[k][1] >= e->h || seen[at] || !alike(engine, at, list[0])) continue;
                seen[at] = true;
                list[count++] = at;
            }
        }
        for (int i = 0; i < count; i++) change(engine, list[i] % e->w, list[i] / e->w, false);
    }
    free(list);
    free(seen);
}

// As text, one row a line
static char* as_text(const OPXEditor* e) {
    char* text = malloc((size_t)(e->w + 1) * (size_t)e->h + 1), *at = text;
    for (int y = 0; text && y < e->h; y++) {
        memcpy(at, e->rows + y * e->w, (size_t)e->w);
        at += e->w;
        *at++ = '\n';
    }
    if (text) *at = '\0';
    return text;
}

static void keep(OpxiumEngine* engine) {   // for when the level is loaded again
    OPXLevelEntry* entry = entry_of(engine);
    char* text = entry ? as_text(&engine->editor) : NULL;
    if (!text) return;
    free(entry->edited);
    entry->edited = text;
}

bool opx_editor_save(OpxiumEngine* engine) {
    OPXEditor* e = &engine->editor;
    if (!e->open) return false;
    bool ok = false;
    char file[128], path[OPX_PATH_MAX];
    if (!e->symbols) {
        snprintf(file, sizeof(file), "assets/%s", engine->scene.tilemapFile);
        ok = opx_tilemap_save(&engine->scene.map, &engine->project, engine->scene.tilemapFile);
    } else {
        OPXLevelEntry* entry = entry_of(engine);
        if (entry->level->file) snprintf(file, sizeof(file), "%s", entry->level->file);
        else snprintf(file, sizeof(file), "%s.txt", entry->name);
        char* text = as_text(e);
        // Beside it first, so that a full disk does not cost the level
        char half[OPX_PATH_MAX + 8];
        ok = text && opx_project_resolve(&engine->project, OPX_DIR_SCENES, file, path, sizeof(path));
        snprintf(half, sizeof(half), "%s.new", ok ? path : "");
        FILE* f = ok ? fopen(half, "wb") : NULL;
        ok = f && fwrite(text, 1, strlen(text), f) == strlen(text);
        if (f) ok = fclose(f) == 0 && ok;
        ok = ok && opx_platform_replace(half, path);
        free(text);
        if (ok && entry->level->file) { free(entry->edited); entry->edited = NULL; }
        if (ok && !entry->level->file) printf("[Opxium Editor] Put .file = \"%s\" in the level %s, in place of .rows, to use it\n", file, entry->name);
    }
    snprintf(e->told, sizeof(e->told), ok ? "Saved %s" : "Could not write %s", file);
    if (!ok) fprintf(stderr, "[Opxium Editor] %s\n", e->told);
    if (ok) e->unsaved = false;
    return ok;
}

static void resize(OpxiumEngine* engine, int w, int h) {
    OPXEditor* e = &engine->editor;
    if (w < 1 || h < 1 || h > OPX_LEVEL_MAX_ROWS || w > 4096) return;
    char* rows = malloc((size_t)w * (size_t)h);
    if (!rows) return;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) rows[y * w + x] = x < e->w && y < e->h ? e->rows[y * e->w + x] : '.';
    free(e->rows);
    e->rows = rows;
    e->w = w;
    e->h = h;
    e->done = e->editCount = 0;   // their places are of the old size
    e->changed = e->unsaved = true;
    keep(engine);
    opx_scene_restart(engine);
}

// ── Opening ───────────────────────────────────────────────────────────────────

void opx_editor_open(OpxiumEngine* engine, bool open) {
    OPXEditor* e = &engine->editor;
    if (open == e->open) return;
    if (!open) {
        e->open = false;
        engine->camera = e->gameCamera;
        engine->viewCount = e->gameViews;
        if (e->changed && engine->sceneLoaded && strcmp(engine->scene.name, e->scene) == 0) {
            if (e->symbols && (e->unsaved || !entry_of(engine)->level->file)) keep(engine);
            if (e->symbols || !e->unsaved) opx_scene_restart(engine);
        }
        free(e->rows);
        e->rows = NULL;
        return;
    }
    const OPXScene* scene = &engine->scene;
    const char* why = !engine->sceneLoaded || !scene->hasMap ? "there is no level with tiles"
                    : scene->sourceFile[0] ? "this map is from Tiled or LDtk: change it there, and the game follows when you save" : NULL;
    snprintf(e->scene, sizeof(e->scene), "%s", engine->sceneLoaded ? scene->name : "");
    const OPXLevelEntry* entry = why ? NULL : entry_of(engine);
    e->symbols = entry != NULL;
    if (entry) {
        e->rows = opx_level_rows(engine, entry, &e->w, &e->h);
        if (!e->rows) why = "this level is made by code, not by rows";
        else if (e->w > scene->map.width || e->h > scene->map.height) why = "its file is not what is on the screen";
        if (why) { free(e->rows); e->rows = NULL; }
        for (int i = 0; !why && (i == 0 || !opx_level_symbol(entry->level, e->symbol)) && i < OPX_LEVEL_MAX_LEGEND; i++) e->symbol = entry->level->legend[i].symbol;
    } else if (!why) {
        if (!scene->tilemapFile[0]) why = "its tiles are not in a file of their own";
        e->w = scene->map.width;
        e->h = scene->map.height;
    }
    if (why) {
        fprintf(stderr, "[Opxium Editor] Not here: %s\n", why);
        opx_ui_toast("No editor here: %s", why);
        return;
    }
    e->open = true;
    e->changed = e->unsaved = e->dragging = false;
    e->done = e->editCount = 0;
    e->last = (OPXTileCoord){-1, -1};
    e->told[0] = '\0';
    e->camera = e->gameCamera = engine->camera;
    e->gameViews = engine->viewCount;
    engine->viewCount = 0;
}

void opx_editor_free(OpxiumEngine* engine) {
    free(engine->editor.rows);
    free(engine->editor.edits);
    memset(&engine->editor, 0, sizeof(engine->editor));
    for (int i = 0; i < engine->levelCount; i++) { free(engine->levels[i].edited); engine->levels[i].edited = NULL; }
}

// ── Each frame ────────────────────────────────────────────────────────────────

static void line(OpxiumEngine* engine, OPXTileCoord a, OPXTileCoord b, bool erase) {   // the mouse can skip tiles
    const int steps = abs(b.x - a.x) > abs(b.y - a.y) ? abs(b.x - a.x) : abs(b.y - a.y);
    for (int i = 0; i <= steps; i++) {
        const float t = steps ? (float)i / (float)steps : 0;
        change(engine, (int)roundf(opx_lerp((float)a.x, (float)b.x, t)), (int)roundf(opx_lerp((float)a.y, (float)b.y, t)), erase);
    }
}

void opx_editor_update(OpxiumEngine* engine) {
    OPXEditor* e = &engine->editor;
    const OPXRawInput* in = &engine->rawInput;
    if (!engine->config.debugView || engine->input.textField) return;
    const bool f2 = in->keys[GLFW_KEY_F2];
    if (f2 && !e->keyF2) opx_editor_open(engine, !e->open);
    e->keyF2 = f2;
    if (!e->open) return;
    if (!engine->sceneLoaded || strcmp(engine->scene.name, e->scene) != 0) { e->changed = false; opx_editor_open(engine, false); return; }

    const bool ctrl = in->keys[GLFW_KEY_LEFT_CONTROL] || in->keys[GLFW_KEY_RIGHT_CONTROL] || in->keys[GLFW_KEY_LEFT_SUPER] || in->keys[GLFW_KEY_RIGHT_SUPER];
    const bool shift = in->keys[GLFW_KEY_LEFT_SHIFT] || in->keys[GLFW_KEY_RIGHT_SHIFT];
    const bool alt = in->keys[GLFW_KEY_LEFT_ALT] || in->keys[GLFW_KEY_RIGHT_ALT];
    if (!ctrl) {
        const float step = 700.0f / e->camera.zoom * engine->realDeltaTime;
        #define HELD(a, b) ((in->keys[GLFW_KEY_##a] || in->keys[GLFW_KEY_##b]) ? step : 0.0f)
        e->camera.position.x += HELD(RIGHT, D) - HELD(LEFT, A);
        e->camera.position.y += HELD(DOWN, S) - HELD(UP, W);
        #undef HELD
    }
    if (in->scroll != 0 && !opx_ui_wants_mouse()) e->camera.zoom = opx_clamp(e->camera.zoom * powf(1.15f, in->scroll), 0.25f, 12);
    e->camera.viewW = engine->camera.viewW;
    e->camera.viewH = engine->camera.viewH;
    e->camera.ground = engine->camera.ground;
    e->camera.shake = vec2(0, 0);
    engine->camera = e->camera;

    if (ctrl && in->keys[GLFW_KEY_Z] && !e->keyZ) undo(engine, shift);
    if (ctrl && in->keys[GLFW_KEY_Y] && !e->keyY) undo(engine, true);
    if (ctrl && in->keys[GLFW_KEY_S] && !e->keyS) opx_editor_save(engine);
    const bool left = in->mouse[GLFW_MOUSE_BUTTON_LEFT], right = in->mouse[GLFW_MOUSE_BUTTON_RIGHT];
    const OPXTileCoord at = opx_mouse_tile(engine);
    const bool inside = at.x >= 0 && at.y >= 0 && at.x < e->w && at.y < e->h;
    if ((left && !e->mouseLeft) || (right && !e->mouseRight)) {   // a new stroke; one that began on a panel paints nothing
        e->overUI = opx_ui_wants_mouse();
        e->stroke++;
        e->last = at;
        e->corner = at;
        e->dragging = left && shift && !e->overUI;
    }
    if (!ctrl && in->keys[GLFW_KEY_F] && !e->keyF && inside) { e->stroke++; fill(engine, at.x, at.y); }
    if (left && alt && inside && !e->overUI) {
        if (!e->symbols) e->tile = *opx_tilemap_at(&engine->scene.map, at.x, at.y);
        else if (opx_level_symbol(entry_of(engine)->level, e->rows[at.y * e->w + at.x])) e->symbol = e->rows[at.y * e->w + at.x];
    } else if (e->dragging && !left) {
        const int x0 = e->corner.x < at.x ? e->corner.x : at.x, x1 = e->corner.x < at.x ? at.x : e->corner.x;
        const int y0 = e->corner.y < at.y ? e->corner.y : at.y, y1 = e->corner.y < at.y ? at.y : e->corner.y;
        for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < e->h; y++) for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < e->w; x++) change(engine, x, y, false);
        e->dragging = false;
    } else if ((left || right) && !e->overUI && !e->dragging) {
        line(engine, e->last, at, right);
        e->last = at;
    }
    e->mouseLeft = left; e->mouseRight = right;
    e->keyZ = in->keys[GLFW_KEY_Z]; e->keyY = in->keys[GLFW_KEY_Y]; e->keyS = in->keys[GLFW_KEY_S]; e->keyF = in->keys[GLFW_KEY_F];
}

static void box(OpxiumEngine* engine, OPXTileCoord a, OPXTileCoord b, uint32_t color, float width) {
    const float s = engine->scene.map.tileSize;
    const float x0 = (float)(a.x < b.x ? a.x : b.x) * s, x1 = (float)((a.x < b.x ? b.x : a.x) + 1) * s;
    const float y0 = (float)(a.y < b.y ? a.y : b.y) * s, y1 = (float)((a.y < b.y ? b.y : a.y) + 1) * s;
    const Vec2 c[5] = {vec2(x0, y0), vec2(x1, y0), vec2(x1, y1), vec2(x0, y1), vec2(x0, y0)};
    for (int i = 0; i < 4; i++) opx_draw_line(engine, c[i], c[i + 1], color, width, OPX_LAYER_OVERLAY);
}

void opx_editor_draw(OpxiumEngine* engine) {
    const OPXEditor* e = &engine->editor;
    if (!e->open) return;
    box(engine, (OPXTileCoord){0, 0}, (OPXTileCoord){e->w - 1, e->h - 1}, 0x5EC8F2, 2);
    const OPXTileCoord at = opx_mouse_tile(engine);
    if (at.x >= 0 && at.y >= 0 && at.x < e->w && at.y < e->h) box(engine, e->dragging ? e->corner : at, at, 0xFFD166, 2);
}

// The letters of what is put there without a tile of its own
static void draw_symbols(OpxiumEngine* engine) {
    const OPXEditor* e = &engine->editor;
    const OPXLevel* level = entry_of(engine)->level;
    int x0, y0, x1, y1;
    opx_tilemap_visible_range(&engine->scene.map, &engine->camera, &x0, &y0, &x1, &y1);
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < e->h; y++)
        for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < e->w; x++) {
            const char symbol = e->rows[y * e->w + x];
            const OPXLegend* it = opx_level_symbol(level, symbol);
            if (it ? !it->spawn : symbol == '.' || symbol == ' ') continue;
            const Vec2 middle = opx_tilemap_tile_center(&engine->scene.map, (OPXTileCoord){x, y});
            const OPXTile* tile = opx_tilemap_at(&engine->scene.map, x, y);
            const Vec2 on = opx_camera_world_to_screen(&engine->camera, vec3(middle.x, middle.y, tile && tile->id != OPX_TILE_NONE ? tile->height : 0));
            opx_uirender_rect(&engine->uiRenderer, on.x - 8, on.y - 9, 16, 18, it ? 30 : 200, 34, it ? 50 : 40, 210);
            opx_uirender_text(&engine->uiRenderer, on.x - 4, on.y - 8, 15, &symbol, 1, 255, 255, 255, 255);
        }
}

static OPXUIPicture picture_of(const OpxiumEngine* engine, int tile) {
    return (OPXUIPicture){.texture = engine->scene.tileset.texture, .src = opx_sheet_frame(&engine->scene.tileset.sheet, tile)};
}

static void choose_symbol(OpxiumEngine* engine) {
    OPXEditor* e = &engine->editor;
    const OPXLevel* level = entry_of(engine)->level;
    int count = 0;
    while (count < OPX_LEVEL_MAX_LEGEND && level->legend[count].symbol) count++;
    for (int i = 0; i < count; i += 6) OPX_UI_ROW() for (int k = i; k < i + 6 && k < count; k++) {
        const OPXLegend* it = &level->legend[k];
        char id[32];
        snprintf(id, sizeof(id), "%c##edit%d", it->symbol == '#' ? '=' : it->symbol, k);   // ## would hide it
        const bool shown = engine->scene.hasTileset && !(it->spawn && it->tile == 0);
        opx_ui_width(36);
        if (shown ? opx_ui_icon_button(id, picture_of(engine, it->top ? it->top : it->tile), 24)
                  : opx_ui_button_styled(id, it->symbol == e->symbol ? OPX_UI_PRIMARY : OPX_UI_NORMAL)) e->symbol = it->symbol;
        opx_ui_tooltip("%c  %s", it->symbol, it->spawn ? it->spawn : it->flags & OPX_TILE_BLOCKED ? "solid" : "tile");
    }
    const OPXLegend* now = opx_level_symbol(level, e->symbol);
    if (now) opx_ui_text("%c  %s", now->symbol, now->spawn ? now->spawn : now->flags & OPX_TILE_BLOCKED ? "solid" : "tile");
    OPX_UI_ROW() {
        if (opx_ui_button("Wider##edit")) resize(engine, e->w + 1, e->h);
        if (opx_ui_button("Less##editw")) resize(engine, e->w - 1, e->h);
        if (opx_ui_button("Taller##edit")) resize(engine, e->w, e->h + 1);
        if (opx_ui_button("Less##edith")) resize(engine, e->w, e->h - 1);
    }
}

static void choose_tile(OpxiumEngine* engine) {
    OPXEditor* e = &engine->editor;
    enum { PAGE = 64 };
    const int frames = engine->scene.hasTileset ? opx_sheet_frame_count(&engine->scene.tileset.sheet) : 0;
    for (int i = e->page * PAGE; i < (e->page + 1) * PAGE && i < frames; i += 8) OPX_UI_ROW() for (int k = i; k < i + 8 && k < frames; k++) {
        char id[32];
        snprintf(id, sizeof(id), "tile##edit%d", k);
        if (opx_ui_icon_button(id, picture_of(engine, k), 20)) e->tile.id = (uint16_t)k;
    }
    if (frames > PAGE) OPX_UI_ROW() {
        if (opx_ui_button("Before##edit") && e->page > 0) e->page--;
        if (opx_ui_button("After##edit") && (e->page + 1) * PAGE < frames) e->page++;
    }
    bool solid = (e->tile.flags & OPX_TILE_BLOCKED) != 0;
    int height = e->tile.height;
    if (opx_ui_checkbox("Solid##edit", &solid)) e->tile.flags ^= OPX_TILE_BLOCKED;
    if (opx_ui_slider_int("Height##edit", &height, 0, 15)) e->tile.height = (uint8_t)height;
    opx_ui_small("tile %d", e->tile.id);
}

void opx_editor_ui(OpxiumEngine* engine) {
    OPXEditor* e = &engine->editor;
    if (!e->open) return;
    if (e->symbols) draw_symbols(engine);
    OPXUITheme* theme = opx_ui_theme();
    const OPXUITheme before = *theme;
    *theme = opx_ui_theme_dark();
    theme->smallSize = 13; theme->textSize = 14; theme->controlHeight = 26; theme->padding = 10; theme->gap = 5; theme->controlWidth = 200;
    bool close = false;
    OPX_UI_SCREEN_PANEL(OPX_UI_TOP_LEFT) {
        opx_ui_text("%s%s, %d x %d", e->scene, e->unsaved ? " *" : "", e->w, e->h);
        if (e->symbols) choose_symbol(engine);
        else choose_tile(engine);
        OPX_UI_ROW() {
            if (opx_ui_button("Undo##edit")) undo(engine, false);
            if (opx_ui_button("Redo##edit")) undo(engine, true);
            if (opx_ui_button("Save##edit")) opx_editor_save(engine);
            close = opx_ui_button("Play##edit");
        }
        opx_ui_small("Shift: rectangle   Alt: choose   F: fill   right: take away");
        if (e->told[0]) opx_ui_small("%s", e->told);
    }
    *theme = before;
    if (close) opx_editor_open(engine, false);
}
