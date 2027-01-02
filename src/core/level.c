#include "opxium/level.h"
#include "opxium/engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char* text; int length; } Row;

static char* copy_of(const char* text) {
    char* copy = malloc(strlen(text) + 1);
    return copy ? strcpy(copy, text) : NULL;
}

static const OPXLegend* look_up(const OPXLevel* level, char symbol) {
    for (int i = 0; i < OPX_LEVEL_MAX_LEGEND && level->legend[i].symbol; i++)
        if (level->legend[i].symbol == symbol) return &level->legend[i];
    return NULL;
}

// Does this symbol only place something, without a tile of its own?
static bool only_spawns(const OPXLegend* e) { return e->spawn && e->tile == 0; }

static int split_rows(const OPXLevel* level, const char* text, Row* rows, int* width) {
    int count = 0;
    *width = 0;
    while (count < OPX_LEVEL_MAX_ROWS) {
        Row row;
        if (text) {
            if (!*text) break;
            row.text = text;
            row.length = (int)strcspn(text, "\r\n");
            text += row.length;
            if (*text == '\r') text++;
            if (*text == '\n') text++;
        } else {
            if (!level->rows[count]) break;
            row.text = level->rows[count];
            row.length = (int)strlen(row.text);
        }
        if (row.length > *width) *width = row.length;
        rows[count++] = row;
    }
    if (text && *text) fprintf(stderr, "[Opxium Level] Only the first %d rows are used\n", OPX_LEVEL_MAX_ROWS);
    while (text && count > 0 && rows[count - 1].length == 0) count--;   // blank lines at the end of a file
    return count;
}

static char symbol_at(const Row* rows, int rowCount, int x, int y) {
    return y >= 0 && y < rowCount && x < rows[y].length ? rows[y].text[x] : '.';
}

static void place_tile(const OPXLevel* level, const Row* rows, int rowCount, int x, int y, const OPXLegend* e, OPXTile* tile) {
    tile->id = (uint16_t)e->tile;
    if (e->top) {
        // Open space above is anything that is not also this kind of tile
        const OPXLegend* above = look_up(level, symbol_at(rows, rowCount, x, y - 1));
        if (y > 0 && (!above || above->tile != e->tile || only_spawns(above))) tile->id = (uint16_t)e->top;
    }
    tile->height = (uint8_t)e->height;
    tile->flags  = e->flags;
}

static int mistakes;   // found while building, for opx_levels_check

static bool check_legend(const OPXLevel* level, const char* name, int tileCount) {
    bool good = true;
    mistakes = 0;
    for (int i = 0; i < OPX_LEVEL_MAX_LEGEND && level->legend[i].symbol; i++) {
        const OPXLegend* e = &level->legend[i];
        int last = e->frames > 1 ? e->tile + e->frames - 1 : e->tile;
        if (e->top > last) last = e->top;
        if (e->tile < 0 || e->top < 0 || (tileCount > 0 && last >= tileCount)) {
            fprintf(stderr, "[Opxium Level] %s: '%c' uses tile %d, but there are only tiles 0 to %d\n", name, e->symbol,
                    e->tile < 0 ? e->tile : e->top < 0 ? e->top : last, tileCount - 1);
            good = false;
        }
        if (e->on && !look_up(level, e->on)) {
            fprintf(stderr, "[Opxium Level] %s: '%c' stands on '%c', which is not in the legend\n", name, e->symbol, e->on);
            good = false;
        }
        if (e->height < 0 || e->height > 255) {
            fprintf(stderr, "[Opxium Level] %s: '%c' has height %d; it must be 0 to 255\n", name, e->symbol, e->height);
            good = false;
        }
        if (look_up(level, e->symbol) != e) {
            fprintf(stderr, "[Opxium Level] %s: '%c' is in the legend twice; the first one counts\n", name, e->symbol);
            mistakes++;
        }
    }
    return good;
}

bool opx_level_build(OPXScene* scene, const char* name, const OPXLevel* level, const char* text,
                     float tileSize, int tileCount, void* userData) {
    memset(scene, 0, sizeof(*scene));
    snprintf(scene->name, sizeof(scene->name), "%s", name);
    scene->mode        = level->mode;
    scene->zoom        = level->zoom > 0.0f ? level->zoom : 1.0f;
    scene->heightScale = level->heightScale > 0.0f ? level->heightScale
                       : level->mode == OPX_SCENE_ISOMETRIC ? tileSize * 0.25f : tileSize * 0.5f;
    scene->diamondH    = level->diamondH;
    scene->music       = OPX_INVALID_SOUND;
    if (level->background[0] || level->background[1] || level->background[2]) {
        scene->hasBackground = true;
        memcpy(scene->background, level->background, sizeof(scene->background));
    }
    if (level->ambient[0] || level->ambient[1] || level->ambient[2]) {
        scene->hasAmbient = true;
        memcpy(scene->ambient, level->ambient, sizeof(scene->ambient));
    }
    if (level->music) snprintf(scene->musicFile, sizeof(scene->musicFile), "%s", level->music);

    if (!check_legend(level, name, tileCount)) return false;

    static Row rows[OPX_LEVEL_MAX_ROWS];   // levels are only built one at a time
    int width, rowCount = split_rows(level, text, rows, &width);
    int height = rowCount;
    if (level->width > width) width = level->width;
    if (level->height > height) height = level->height;
    if (width < 1 || height < 1) {
        fprintf(stderr, "[Opxium Level] %s: has no rows, and no width and height to make an empty map of\n", name);
        return false;
    }
    if (!opx_tilemap_create(&scene->map, width, height, tileSize)) return false;
    scene->hasMap = true;

    int unknown = 0;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            OPXTile* tile = opx_tilemap_at(&scene->map, x, y);
            tile->id = OPX_TILE_NONE;
            char symbol = symbol_at(rows, rowCount, x, y);
            const OPXLegend* e = look_up(level, symbol);
            if (!e) {
                if (symbol != '.' && symbol != ' ' && unknown++ < 5)
                    fprintf(stderr, "[Opxium Level] %s: row %d, column %d: '%c' is not in the legend\n", name, y + 1, x + 1, symbol);
                continue;
            }
            if (e->on) place_tile(level, rows, rowCount, x, y, look_up(level, e->on), tile);
            if (!only_spawns(e)) place_tile(level, rows, rowCount, x, y, e, tile);
            if (e->spawn) {
                OPXSceneEntity* entity = opx_scene_add(scene, e->spawn, x, y);
                if (!entity) return false;
                entity->value = e->value;
            }
        }
    }
    if (unknown > 5) fprintf(stderr, "[Opxium Level] %s: ...and %d more\n", name, unknown - 5);

    mistakes += unknown;
    if (level->build) level->build(scene, userData);
    return true;
}

// ── With the engine ───────────────────────────────────────────────────────────

bool opx_level_register(OpxiumEngine* engine, const char* name, const OPXLevel* level, void* userData) {
    if (!name || !*name || strlen(name) >= OPX_SCENE_NAME_MAX || !level) return false;
    OPXLevelEntry* entry = (OPXLevelEntry*)opx_level_find(engine, name);
    if (!entry) {
        if (engine->levelCount >= OPX_MAX_LEVELS) {
            fprintf(stderr, "[Opxium Level] Too many levels (max %d)\n", OPX_MAX_LEVELS);
            return false;
        }
        entry = &engine->levels[engine->levelCount++];
    }
    snprintf(entry->name, sizeof(entry->name), "%s", name);
    entry->level = level;
    entry->userData = userData;
    return true;
}

const OPXLevelEntry* opx_level_find(const OpxiumEngine* engine, const char* name) {
    for (int i = 0; i < engine->levelCount; i++)
        if (strcmp(engine->levels[i].name, name) == 0) return &engine->levels[i];
    return NULL;
}

static void add_effects(OpxiumEngine* engine, const OPXLevel* level, const char* name, OPXTileset* tileset) {
    for (int i = 0; i < OPX_LEVEL_MAX_LEGEND && level->legend[i].symbol; i++) {
        const OPXLegend* e = &level->legend[i];
        if (only_spawns(e) || (e->frames <= 1 && !e->shader)) continue;
        OPXTileEffect effect = {0};
        effect.frames = e->frames;
        effect.fps    = e->fps > 0.0f ? e->fps : 4.0f;
        if (e->shader) effect.shader = opx_assets_shader(engine, e->shader);
        const int ids[2] = {e->tile, e->top};
        for (int k = 0; k < (e->top ? 2 : 1); k++) {
            if (tileset->effectCount >= OPX_TILESET_MAX_EFFECTS) {
                fprintf(stderr, "[Opxium Level] %s: at most %d animated or shaded tiles\n", name, OPX_TILESET_MAX_EFFECTS);
                return;
            }
            effect.id = (uint16_t)ids[k];
            if (k == 1) effect.frames = 0;   // `frames` counts from `tile`
            tileset->effects[tileset->effectCount++] = effect;
        }
    }
}

bool opx_level_load(OpxiumEngine* engine, OPXScene* scene, const OPXLevelEntry* entry) {
    const OPXLevel* level = entry->level;
    OPXArt* art = NULL;
    if (level->pixels) {
        char name[OPX_SCENE_NAME_MAX + 16];
        snprintf(name, sizeof(name), "%s (pixels)", entry->name);
        art = opx_assets_pixels(engine, name, level->pixels);
    } else if (level->tiles) {
        art = opx_assets_sheet(engine, level->tiles, level->tileW, level->tileH, level->tileSpacing);
        if (!art->missing && art->frameCount == 1 && level->tileW == 0)
            fprintf(stderr, "[Opxium Level] %s: %s is a single tile. Put the size in its name (tiles_16x16.png) or set "
                            ".tileW and .tileH\n", entry->name, level->tiles);
    }
    float tileSize = art ? (float)art->frameW : level->tileW > 0 ? (float)level->tileW : 16.0f;

    char* text = NULL;
    if (entry->edited) {
        text = copy_of(entry->edited);
    } else if (level->file) {
        text = opx_project_read_file(&engine->project, OPX_DIR_SCENES, level->file, NULL);
        if (!text) {
            fprintf(stderr, "[Opxium Level] %s: scenes/%s not found\n", entry->name, level->file);
            return false;
        }
    }
    bool ok = opx_level_build(scene, entry->name, level, text, tileSize, art && !art->missing ? art->frameCount : 0, entry->userData);
    free(text);
    if (ok && art) {
        opx_assets_as_tiles(engine, art);
        scene->tileset.texture = art->texture;
        scene->tileset.sheet   = art->sheet;
        scene->hasTileset = true;
        add_effects(engine, level, entry->name, &scene->tileset);
    }
    return ok;
}

// ── For the editor and the check ──────────────────────────────────────────────

const OPXLegend* opx_level_symbol(const OPXLevel* level, char symbol) { return look_up(level, symbol); }

void opx_level_place(const OPXLevel* level, const char* symbols, int w, int h, OPXTilemap* map, int x, int y) {
    OPXTile* tile = opx_tilemap_at(map, x, y);
    if (!tile || x >= w || y >= h) return;
    static Row rows[OPX_LEVEL_MAX_ROWS];
    for (int i = 0; i < h; i++) rows[i] = (Row){symbols + (size_t)i * (size_t)w, w};
    *tile = (OPXTile){.id = OPX_TILE_NONE};
    const OPXLegend* e = look_up(level, rows[y].text[x]);
    if (!e) return;
    if (e->on && look_up(level, e->on)) place_tile(level, rows, h, x, y, look_up(level, e->on), tile);
    if (!only_spawns(e)) place_tile(level, rows, h, x, y, e, tile);
}

char* opx_level_rows(OpxiumEngine* engine, const OPXLevelEntry* entry, int* w, int* h) {
    char* text = entry->edited ? copy_of(entry->edited) : entry->level->file ? opx_project_read_file(&engine->project, OPX_DIR_SCENES, entry->level->file, NULL) : NULL;
    static Row rows[OPX_LEVEL_MAX_ROWS];
    int width, height = split_rows(entry->level, text, rows, &width);
    if (!text && entry->level->file) height = 0;
    char* out = width > 0 && height > 0 ? malloc((size_t)width * (size_t)height) : NULL;
    for (int y = 0; out && y < height; y++)
        for (int x = 0; x < width; x++) out[y * width + x] = symbol_at(rows, height, x, y);
    free(text);
    *w = width;
    *h = height;
    return out;
}

static bool can_spawn(const OpxiumEngine* engine, const char* type) {
    for (int i = 0; i < engine->spawnTypes.count; i++) if (strcmp(engine->spawnTypes.entries[i].type, type) == 0) return true;
    return false;
}

int opx_levels_check(OpxiumEngine* engine) {
    int all = 0;
    for (int i = 0; i < engine->levelCount; i++) {
        OPXScene* scene = calloc(1, sizeof(OPXScene));
        OPXLevel* level = malloc(sizeof(OPXLevel));
        if (scene && level) {
            *level = *engine->levels[i].level;
            level->build = NULL;   // it may change the game
            OPXLevelEntry entry = engine->levels[i];
            entry.level = level;
            mistakes = 0;
            const bool empty = !level->rows[0] && !level->file && level->width < 1;
            if (!empty && !opx_level_load(engine, scene, &entry)) mistakes++;
            for (int k = 0; k < OPX_LEVEL_MAX_LEGEND && level->legend[k].symbol; k++) {
                const char* spawn = level->legend[k].spawn;
                if (!spawn || can_spawn(engine, spawn)) continue;
                fprintf(stderr, "[Opxium Level] %s: '%c' makes a \"%s\", which has no opx_scene_register\n", entry.name, level->legend[k].symbol, spawn);
                mistakes++;
            }
            all += mistakes;
            opx_scene_free(scene, NULL);
        }
        free(scene);
        free(level);
    }
    printf("[Opxium Level] %d levels checked, %d mistakes\n", engine->levelCount, all);
    return all;
}
