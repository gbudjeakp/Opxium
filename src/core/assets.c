#ifndef __APPLE__
#define _DEFAULT_SOURCE   // opendir and strcasecmp under -std=c11
#endif

#include "opxium/assets.h"
#include "opxium/engine.h"
#include "opxium/particles.h"
#include "platform.h"
#include "loader.h"
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

static uint32_t key_hash(const char* key) {
    uint32_t h = 2166136261u;   // FNV-1a
    for (const unsigned char* c = (const unsigned char*)key; *c; c++) h = (h ^ *c) * 16777619u;
    return h;
}

static OPXAssetEntry* find_entry(const OPXAssetMap* map, const char* key, uint32_t hash) {
    for (int i = 0; i < map->count; i++)
        if (map->entries[i].hash == hash && strcmp(map->entries[i].key, key) == 0) return &map->entries[i];
    return NULL;
}

bool opx_assetmap_find(const OPXAssetMap* map, const char* key, uint32_t* value) {
    const OPXAssetEntry* e = find_entry(map, key, key_hash(key));
    if (e && value) *value = e->value;
    return e != NULL;
}

bool opx_assetmap_add(OPXAssetMap* map, const char* key, uint32_t value) {
    if (strlen(key) >= OPX_ASSET_KEY_MAX) return false;
    uint32_t hash = key_hash(key);
    OPXAssetEntry* e = find_entry(map, key, hash);
    if (e) {
        e->value = value;
        return true;
    }
    if (map->count >= map->capacity) {
        int bigger = map->capacity ? map->capacity * 2 : 64;
        OPXAssetEntry* grown = realloc(map->entries, sizeof(OPXAssetEntry) * (size_t)bigger);
        if (!grown) return false;
        map->entries = grown;
        map->capacity = bigger;
    }
    e = &map->entries[map->count++];
    snprintf(e->key, OPX_ASSET_KEY_MAX, "%s", key);
    e->value = value;
    e->hash = hash;
    return true;
}

void opx_assetmap_free(OPXAssetMap* map) {
    free(map->entries);
    memset(map, 0, sizeof(*map));
}

// ── Noticing that files change ────────────────────────────────────────────────

static void mix(uint64_t* stamp, uint64_t value) { *stamp = (*stamp ^ value) * 1099511628211u; }

static bool mix_file(uint64_t* stamp, const char* path, bool* isFolder) {
    struct stat st;
    if (stat(path, &st) != 0) return false;
    mix(stamp, opx_platform_changed(path));
    mix(stamp, (uint64_t)st.st_size);
    if (isFolder) *isFolder = S_ISDIR(st.st_mode);
    return true;
}

uint64_t opx_assets_stamp(const char* path) {
    uint64_t stamp = 14695981039346656037u;
    bool folder = false;
    if (!mix_file(&stamp, path, &folder)) return 0;
    char other[OPX_PATH_MAX + 300];
    size_t length = strlen(path);
    if (folder) {
        DIR* dir = opendir(path);
        uint64_t all = 0;   // added up, because a folder is not listed in any fixed order
        for (struct dirent* e; dir && (e = readdir(dir));) {
            if (e->d_name[0] == '.') continue;
            uint64_t one = 14695981039346656037u;
            snprintf(other, sizeof(other), "%s/%s", path, e->d_name);
            if (mix_file(&one, other, NULL)) all += one;
        }
        if (dir) closedir(dir);
        mix(&stamp, all);
    } else if (length > 4 && strcasecmp(path + length - 4, ".png") == 0) {
        snprintf(other, sizeof(other), "%.*s.json", (int)(length - 4), path);   // a sheet's description
        mix_file(&stamp, other, NULL);
    }
    return stamp;
}

static void watch(OpxiumEngine* engine, OPXWatchKind kind, const char* name, const char* path, uint32_t id, OPXArt* art) {
    if (!engine->config.hotReload) return;
    OPXAssetWatch* grown = realloc(engine->watches, sizeof(OPXAssetWatch) * (size_t)(engine->watchCount + 1));
    if (!grown) return;
    engine->watches = grown;
    OPXAssetWatch* w = &engine->watches[engine->watchCount++];
    memset(w, 0, sizeof(*w));
    w->kind = kind;
    snprintf(w->name, sizeof(w->name), "%s", name);
    snprintf(w->path, sizeof(w->path), "%s", path);
    w->stamp = opx_assets_stamp(path);
    w->id = id;
    w->art = art;
}

// The file is not there. Most often the name is a little off, so show what is.
static void explain_missing(const char* folder, const char* relative, const char* path) {
    fprintf(stderr, "[Opxium Assets] %s/%s not found.", folder, relative);
    char parent[OPX_PATH_MAX];
    snprintf(parent, sizeof(parent), "%s", path);
    char* slash = strrchr(parent, '/');
    if (slash) *slash = '\0';
    DIR* dir = slash ? opendir(parent) : NULL;
    if (!dir) { fprintf(stderr, " Its folder does not exist either.\n"); return; }
    int count = 0;
    for (struct dirent* e; (e = readdir(dir));) {
        if (e->d_name[0] == '.') continue;
        if (count < 12) fprintf(stderr, "%s %s", count ? "," : " In that folder:", e->d_name);
        count++;
    }
    closedir(dir);
    if (count > 12) fprintf(stderr, " and %d more", count - 12);
    fprintf(stderr, "%s\n", count ? "" : " That folder is empty.");
}

static bool asset_path(const OpxiumEngine* engine, const char* relative, char* path, size_t capacity) {
    if (relative && *relative && opx_project_resolve(&engine->project, OPX_DIR_ASSETS, relative, path, capacity)) return true;
    fprintf(stderr, "[Opxium Assets] Bad path '%s' (must stay inside assets/)\n", relative ? relative : "");
    return false;
}

bool opx_assets_path(const OpxiumEngine* engine, const char* relative, char* path, size_t capacity) {
    return relative && *relative && opx_project_resolve(&engine->project, OPX_DIR_ASSETS, relative, path, capacity);
}

static bool exists(const char* path) { struct stat st; return stat(path, &st) == 0; }

// ── Art ───────────────────────────────────────────────────────────────────────

// Tells the renderer where the pixels of trimmed art are
static void set_trimmed(OpxiumEngine* engine, const OPXArt* art, OPXTextureHandle texture) {
    if (art->trimmed && texture.id != OPX_INVALID_TEXTURE.id &&
        !opx_texture_set_trimmed(&engine->sprites, texture, art->sheetW, art->sheetH, &art->sheet, art->trimmed, art->frameCount)) {
        fprintf(stderr, "[Opxium Assets] Out of memory\n");
        abort();
    }
}

// Gives the picture to the GPU; the copy in memory is not needed after that
static void upload_art(OpxiumEngine* engine, OPXArt* art) {
    if (engine->spritesReady) {
        engine->sprites.loading = art->name;
        art->texture = opx_texture_create(&engine->sprites, art->imageW, art->imageH, art->pixels);
        engine->sprites.loading = NULL;
        set_trimmed(engine, art, art->texture);
    }
    free(art->pixels);
    art->pixels = NULL;
}

static void make_stand_in(OPXArt* art, const char* name, OPXArtCut cut) {
    static const OPXPixelArt PINK = {.rows = {"PPPPKKKK", "PPPPKKKK", "PPPPKKKK", "PPPPKKKK",
                                              "KKKKPPPP", "KKKKPPPP", "KKKKPPPP", "KKKKPPPP"},
                                     .colors = {{'P', 0xFF00FF}, {'K', 0x202020}}};
    if (!opx_art_from_pixels(art, name, &PINK)) memset(art, 0, sizeof(*art));
    art->missing = true;
    art->cut = cut;
}

static OPXArt* find_art(const OpxiumEngine* engine, const char* name, OPXArtCut cut) {
    for (int i = 0; i < engine->artCount; i++) {
        OPXArt* art = engine->arts[i];
        if (strcmp(art->name, name) == 0 && art->cut.cellW == cut.cellW && art->cut.cellH == cut.cellH &&
            art->cut.spacing == cut.spacing)
            return art;
    }
    return NULL;
}

static OPXArt* new_art(OpxiumEngine* engine) {
    OPXArt** grown = realloc(engine->arts, sizeof(OPXArt*) * (size_t)(engine->artCount + 1));
    if (grown) engine->arts = grown;
    OPXArt* art = grown ? calloc(1, sizeof(OPXArt)) : NULL;
    if (!art) { fprintf(stderr, "[Opxium Assets] Out of memory\n"); abort(); }
    engine->arts[engine->artCount++] = art;
    return art;
}

bool opx_assets_has_art(const OpxiumEngine* engine, const char* relative, OPXArtCut cut) { return find_art(engine, relative, cut) != NULL; }

void opx_assets_take_art(OpxiumEngine* engine, const char* relative, const char* path, OPXArtCut cut, OPXArt* read) {
    OPXArt* art = new_art(engine);
    *art = *read;
    snprintf(art->name, sizeof(art->name), "%s", relative);
    art->cut = cut;
    upload_art(engine, art);
    watch(engine, OPX_WATCH_ART, relative, path, 0, art);
}

static OPXArt* load_art(OpxiumEngine* engine, const char* relative, OPXArtCut cut) {
    OPXArt* art = find_art(engine, relative ? relative : "", cut);
    if (!art && opx_loader_claim_art(engine, relative, cut)) art = find_art(engine, relative, cut);
    if (art) return art;
    art = new_art(engine);

    char path[OPX_PATH_MAX];
    if (!asset_path(engine, relative, path, sizeof(path))) {
        make_stand_in(art, relative, cut);
        upload_art(engine, art);
        return art;
    }
    if (!opx_art_exists(path)) {
        explain_missing("assets", relative, path);
        make_stand_in(art, relative, cut);
    } else if (!opx_art_load(art, path, cut)) {
        make_stand_in(art, relative, cut);
    }
    snprintf(art->name, sizeof(art->name), "%s", relative);
    art->cut = cut;
    upload_art(engine, art);
    watch(engine, OPX_WATCH_ART, relative, path, 0, art);
    return art;
}

OPXArt* opx_assets_art(OpxiumEngine* engine, const char* relative) {
    return load_art(engine, relative, (OPXArtCut){0, 0, 0});
}

OPXArt* opx_assets_sheet(OpxiumEngine* engine, const char* relative, int cellW, int cellH, int spacing) {
    if (cellW <= 0 || cellH <= 0) return opx_assets_art(engine, relative);
    return load_art(engine, relative, (OPXArtCut){cellW, cellH, spacing > 0 ? spacing : 0});
}

OPXArt* opx_assets_pixels(OpxiumEngine* engine, const char* name, const OPXPixelArt* source) {
    OPXArt* art = find_art(engine, name, (OPXArtCut){0});
    if (art) return art;
    art = new_art(engine);
    if (!opx_art_from_pixels(art, name, source)) make_stand_in(art, name, (OPXArtCut){0});
    upload_art(engine, art);
    return art;
}

static bool reload_art(OpxiumEngine* engine, OPXArt* art, const char* path) {
    OPXArt fresh;
    if (!(art->whole ? opx_art_load_whole : opx_art_load)(&fresh, path, art->cut)) return false;

    // Clips your code added belong to the code, not to the file
    for (int i = 0; i < art->clipCount; i++) {
        const OPXArtClip* c = &art->clips[i];
        if (c->fromCode) opx_art_clip(&fresh, c->name, c->first, c->count, c->fps);
    }
    for (int i = 0; i < art->eventCount; i++)
        if (art->events[i].fromCode) opx_art_add_event(&fresh, art->events[i].name, art->events[i].frame);
    for (int i = 0; i < art->boxCount; i++) {
        const OPXArtBox* b = &art->boxes[i];
        if (b->fromCode) opx_art_add_box(&fresh, b->name, b->first, b->count, b->rect);
    }
    if (engine->spritesReady) {
        if (art->texture.id == OPX_INVALID_TEXTURE.id)
            art->texture = opx_texture_create(&engine->sprites, fresh.imageW, fresh.imageH, fresh.pixels);
        else if (!opx_texture_replace(&engine->sprites, art->texture, fresh.imageW, fresh.imageH, fresh.pixels)) {
            opx_art_free(&fresh);
            return false;
        }
        set_trimmed(engine, &fresh, art->texture);
    }
    free(fresh.pixels);
    fresh.pixels     = NULL;
    fresh.texture    = art->texture;
    fresh.cut        = art->cut;
    fresh.generation = art->generation + 1;
    snprintf(fresh.name, sizeof(fresh.name), "%s", art->name);
    opx_art_free(art);
    *art = fresh;
    if (engine->sceneLoaded && engine->scene.hasTileset && engine->scene.tileset.texture.id == art->texture.id)
        engine->scene.tileset.sheet = art->sheet;
    return true;
}

void opx_assets_as_tiles(OpxiumEngine* engine, OPXArt* art) {
    if (!art || art->whole) return;
    art->whole = true;   // also when the file is read again later
    char path[OPX_PATH_MAX];
    if (art->trimmed && (!asset_path(engine, art->name, path, sizeof(path)) || !reload_art(engine, art, path)))
        fprintf(stderr, "[Opxium Assets] Cannot use %s for tiles\n", art->name);
}

OPXSpriteDraw opx_art_world_sprite(const OpxiumEngine* engine, const OPXArtPlayer* player, Vec3 feet) {
    const OPXCamera* cam = &engine->camera;
    Vec2 screen = opx_camera_world_to_screen(cam, feet);
    OPXSpriteDraw s = opx_art_sprite(player, roundf(screen.x), roundf(screen.y), cam->zoom);
    s.origin = vec2(0.5f, 1.0f);
    s.depth  = opx_camera_depth(cam, feet);
    return s;
}

void opx_art_draw(OpxiumEngine* engine, const OPXArtPlayer* player, Vec3 feet, bool flipX) {
    OPXSpriteDraw s = opx_art_world_sprite(engine, player, feet);
    s.flipX = flipX;
    opx_sprite_draw(&engine->sprites, &s);
}

bool opx_outfit_sprite(const OpxiumEngine* engine, const OPXOutfit* outfit, int slot, Vec3 feet, OPXSpriteDraw* out) {
    const int frame = opx_outfit_frame(outfit, slot);
    if (frame < 0) return false;
    const OPXArt* art = outfit->slots[slot].art;
    const uint32_t rgb = outfit->slots[slot].rgb;
    *out = opx_art_world_sprite(engine, &outfit->player, feet);
    out->texture  = art->texture;
    out->src      = opx_sheet_frame(&art->sheet, frame);
    out->size     = vec2(out->src.w * engine->camera.zoom, out->src.h * engine->camera.zoom);
    out->color[0] = (uint8_t)(rgb >> 16);
    out->color[1] = (uint8_t)(rgb >> 8);
    out->color[2] = (uint8_t)rgb;
    return true;
}

void opx_outfit_draw(OpxiumEngine* engine, const OPXOutfit* outfit, Vec3 feet, bool flipX) {
    for (int slot = 0; slot < OPX_OUTFIT_SLOTS; slot++) {   // at one depth, so they keep this order
        OPXSpriteDraw s;
        if (!opx_outfit_sprite(engine, outfit, slot, feet, &s)) continue;
        s.flipX = flipX;
        opx_sprite_draw(&engine->sprites, &s);
    }
}

// ── Shaders ───────────────────────────────────────────────────────────────────

OPXShaderHandle opx_assets_shader(OpxiumEngine* engine, const char* name) {
    if (!engine->spritesReady) return OPX_DEFAULT_SHADER;
    uint32_t id;
    if (opx_assetmap_find(&engine->shaderCache, name, &id)) return (OPXShaderHandle){id};

    char relative[OPX_ASSET_KEY_MAX + 16], source[OPX_PATH_MAX], compiled[OPX_PATH_MAX];
    snprintf(relative, sizeof(relative), "shaders/%s", name);
    if (!asset_path(engine, relative, source, sizeof(source))) return OPX_DEFAULT_SHADER;
    snprintf(relative, sizeof(relative), "shaders/%s.spv", name);
    if (!opx_project_build_path(&engine->project, relative, compiled, sizeof(compiled))) return OPX_DEFAULT_SHADER;

    OPXShaderHandle shader = OPX_DEFAULT_SHADER;
    if (exists(compiled)) {
        shader = opx_shader_load(&engine->sprites, compiled);
        if (shader.id != 0) watch(engine, OPX_WATCH_SHADER, name, compiled, shader.id, NULL);
    } else if (exists(source)) {
        fprintf(stderr, "[Opxium Assets] assets/shaders/%s is not compiled. Build the game with make (only .frag files "
                        "are compiled)\n", name);
    } else {
        explain_missing("assets/shaders", name, source);
    }
    opx_assetmap_add(&engine->shaderCache, name, shader.id);   // also when it failed: say it once
    return shader;
}

// ── Reading changed files again ───────────────────────────────────────────────

// Pictures that were put together into one are not watched on their own
static uint64_t joined_stamp(const OpxiumEngine* engine) {
    uint64_t stamp = 0;
    char path[OPX_PATH_MAX];
    for (int i = 0; engine->scene.partCount > 0 && i < engine->scene.pictureCount; i++)
        if (opx_project_resolve(&engine->project, OPX_DIR_ASSETS, engine->scene.pictures[i].file, path, sizeof(path))) stamp += opx_assets_stamp(path);
    return stamp;
}

uint64_t opx_assets_scene_stamp(const OpxiumEngine* engine) {
    const OPXLevelEntry* level = opx_level_find(engine, engine->scene.name);
    char relative[OPX_SCENE_NAME_MAX + 8], path[OPX_PATH_MAX];
    if (level) {
        if (!level->level->file) return 0;   // it is in the C code
        return opx_project_resolve(&engine->project, OPX_DIR_SCENES, level->level->file, path, sizeof(path)) ? opx_assets_stamp(path) : 0;
    }
    if (engine->scene.sourceFile[0])   // a map from Tiled or LDtk
        return opx_project_resolve(&engine->project, OPX_DIR_SCENES, engine->scene.sourceFile, path, sizeof(path)) ? opx_assets_stamp(path) + joined_stamp(engine) : 0;
    uint64_t stamp = 0;
    snprintf(relative, sizeof(relative), "%s.json", engine->scene.name);
    if (opx_project_resolve(&engine->project, OPX_DIR_SCENES, relative, path, sizeof(path))) stamp = opx_assets_stamp(path);
    if (opx_project_resolve(&engine->project, OPX_DIR_ASSETS, engine->scene.tilemapFile, path, sizeof(path)))
        stamp += opx_assets_stamp(path);
    return stamp;
}

static bool reload_style(OpxiumEngine* engine, OPXParticleStyle* style, const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    static char text[16384];
    text[fread(text, 1, sizeof(text) - 1, f)] = '\0';
    fclose(f);
    return opx_particle_style_parse(style, text, engine);
}

const OPXParticleStyle* opx_assets_particles(OpxiumEngine* engine, const char* name) {
    static const OPXParticleStyle plain = {.life = {1, 1}, .size = {1, 1}};
    for (int i = 0; i < engine->styleCount; i++) if (strcmp(engine->styles[i].name, name) == 0) return engine->styles[i].style;
    OPXStyleEntry* grown = realloc(engine->styles, sizeof(OPXStyleEntry) * (size_t)(engine->styleCount + 1));
    if (!grown) return &plain;
    engine->styles = grown;
    OPXParticleStyle* style = malloc(sizeof(*style));
    if (!style) return &plain;
    *style = plain;
    OPXStyleEntry* e = &engine->styles[engine->styleCount++];   // before it is read, so that two that name each other end
    snprintf(e->name, sizeof(e->name), "%s", name);
    e->style = style;
    char relative[OPX_ASSET_KEY_MAX + 16], path[OPX_PATH_MAX];
    snprintf(relative, sizeof(relative), "particles/%s", name);
    if (!opx_project_resolve(&engine->project, OPX_DIR_ASSETS, relative, path, sizeof(path))) return style;
    if (!reload_style(engine, style, path)) fprintf(stderr, "[Opxium Assets] assets/%s is not there, or is not JSON\n", relative);
    watch(engine, OPX_WATCH_PARTICLES, name, path, 0, NULL);
    if (engine->watchCount > 0 && engine->config.hotReload) engine->watches[engine->watchCount - 1].style = style;
    return style;
}

void opx_assets_reload_changed(OpxiumEngine* engine) {
    for (int i = 0; i < engine->watchCount; i++) {
        OPXAssetWatch* w = &engine->watches[i];
        uint64_t stamp = opx_assets_stamp(w->path);
        if (stamp == w->stamp || stamp == 0) continue;   // some editors delete the file while they save
        w->stamp = stamp;
        bool ok = false;
        if (w->kind == OPX_WATCH_ART) ok = reload_art(engine, w->art, w->path);
        else if (w->kind == OPX_WATCH_TEXTURE) ok = opx_texture_reload(&engine->sprites, (OPXTextureHandle){w->id}, w->path);
        else if (w->kind == OPX_WATCH_PARTICLES) ok = reload_style(engine, w->style, w->path);
        else ok = opx_shader_reload(&engine->sprites, (OPXShaderHandle){w->id}, w->path);
        if (ok) printf("[Opxium] %s changed; now showing the new one\n", w->name);
        else fprintf(stderr, "[Opxium] %s changed but cannot be read; keeping the old one\n", w->name);
    }
    if (engine->sceneLoaded && !engine->pendingScene[0]) {
        uint64_t stamp = opx_assets_scene_stamp(engine);
        if (stamp != engine->sceneStamp && stamp != 0) {
            engine->sceneStamp = stamp;
            printf("[Opxium] The level %s changed; starting it again\n", engine->scene.name);
            opx_scene_restart(engine);
        }
    }
}

void opx_assets_free(OpxiumEngine* engine) {
    opx_loader_free(engine);
    opx_art_forget_packed();
    for (int i = 0; i < engine->artCount; i++) {
        opx_art_free(engine->arts[i]);
        free(engine->arts[i]);
    }
    free(engine->arts);
    free(engine->watches);
    for (int i = 0; i < engine->styleCount; i++) free(engine->styles[i].style);
    free(engine->styles);
    engine->styles = NULL;
    engine->styleCount = 0;
    engine->arts = NULL;
    engine->watches = NULL;
    engine->artCount = engine->watchCount = 0;
    opx_assetmap_free(&engine->textureCache);
    opx_assetmap_free(&engine->soundCache);
    opx_assetmap_free(&engine->shaderCache);
    opx_assetmap_free(&engine->fontCache);
}

// ── Textures, tilesets and sounds ─────────────────────────────────────────────

uint16_t opx_assets_font(OpxiumEngine* engine, const char* name) {
    if (!engine->uiReady) return 0;
    uint32_t id;
    if (opx_assetmap_find(&engine->fontCache, name, &id)) return (uint16_t)id;

    char relative[OPX_ASSET_KEY_MAX + 16], path[OPX_PATH_MAX];
    snprintf(relative, sizeof(relative), "fonts/%s", name);
    int font = -1;
    if (asset_path(engine, relative, path, sizeof(path))) {
        size_t size = 0;
        char* data = exists(path) ? opx_project_read_file(&engine->project, OPX_DIR_ASSETS, relative, &size) : NULL;
        if (!data) explain_missing("assets/fonts", name, path);
        else if (engine->uiRenderer.fonts.count == OPX_FONTS_MAX) {
            fprintf(stderr, "[Opxium Assets] Cannot load %s: there are %d fonts already\n", relative, OPX_FONTS_MAX);
            free(data);
        } else if ((font = opx_fonts_add(&engine->uiRenderer.fonts, (unsigned char*)data, size)) < 0)
            fprintf(stderr, "[Opxium Assets] assets/%s is not a TTF or OTF font\n", relative);
    }
    if (font > 0) opx_clay_ui_fonts_changed(&engine->clayUi);
    opx_assetmap_add(&engine->fontCache, name, font > 0 ? (uint32_t)font : 0);   // also when it failed: say it once
    return font > 0 ? (uint16_t)font : 0;
}

void opx_assets_take_texture(OpxiumEngine* engine, const char* relative, const char* path, int width, int height, const unsigned char* rgba) {
    engine->sprites.loading = relative;
    const OPXTextureHandle tex = opx_texture_create(&engine->sprites, width, height, rgba);
    engine->sprites.loading = NULL;
    if (tex.id == OPX_INVALID_TEXTURE.id) return;
    opx_assetmap_add(&engine->textureCache, relative, tex.id);
    watch(engine, OPX_WATCH_TEXTURE, relative, path, tex.id, NULL);
}

OPXTextureHandle opx_assets_texture(OpxiumEngine* engine, const char* relative) {
    if (!engine->spritesReady) {
        fprintf(stderr, "[Opxium Assets] Cannot load %s: the sprite renderer is not running\n", relative);
        return OPX_INVALID_TEXTURE;
    }

    uint32_t id;
    if (opx_assetmap_find(&engine->textureCache, relative, &id)) return (OPXTextureHandle){id};
    if (opx_loader_claim_texture(engine, relative) && opx_assetmap_find(&engine->textureCache, relative, &id)) return (OPXTextureHandle){id};

    char path[OPX_PATH_MAX];
    if (!asset_path(engine, relative, path, sizeof(path))) return OPX_INVALID_TEXTURE;
    if (!opx_art_exists(path)) {
        explain_missing("assets", relative, path);
        return OPX_INVALID_TEXTURE;
    }
    OPXTextureHandle tex = OPX_INVALID_TEXTURE;
    int w, h;
    unsigned char* packed = exists(path) ? NULL : opx_art_read_png(path, &w, &h);   // `opxium share` packed it
    engine->sprites.loading = relative;
    const size_t length = strlen(relative);
    const bool dds = length > 4 && strcmp(relative + length - 4, ".dds") == 0;
    if (packed) tex = opx_texture_create(&engine->sprites, w, h, packed);
    else if (dds) tex = opx_texture_load_dds(&engine->sprites, path);
    else tex = opx_texture_load(&engine->sprites, path);
    engine->sprites.loading = NULL;
    free(packed);
    if (tex.id != OPX_INVALID_TEXTURE.id) {
        opx_assetmap_add(&engine->textureCache, relative, tex.id);
        if (!dds) watch(engine, OPX_WATCH_TEXTURE, relative, path, tex.id, NULL);
    }
    return tex;
}

bool opx_assets_tileset(OpxiumEngine* engine, const char* relative, int cellW, int cellH,
                        int spacing, OPXTileset* out) {
    OPXTextureHandle tex = opx_assets_texture(engine, relative);
    int w, h;
    if (tex.id == OPX_INVALID_TEXTURE.id || !opx_texture_size(&engine->sprites, tex, &w, &h)) return false;

    out->effectCount = 0;
    out->texture = tex;
    out->sheet   = opx_sheet_make(w, h, cellW, cellH, spacing);
    if (opx_sheet_frame_count(&out->sheet) <= 0) {
        fprintf(stderr, "[Opxium Assets] %s (%dx%d) does not fit %dx%d tiles\n", relative, w, h, cellW, cellH);
        return false;
    }
    return true;
}

static OPXSoundHandle load_sound(OpxiumEngine* engine, const char* relative, bool streaming, bool ahead) {
    if (!engine->audio) return OPX_INVALID_SOUND;

    // The same file can be loaded both ways, so the cache key includes how it was loaded
    char key[OPX_ASSET_KEY_MAX];
    snprintf(key, sizeof(key), "%c:%s", streaming ? 's' : 'd', relative);

    uint32_t id;
    if (opx_assetmap_find(&engine->soundCache, key, &id)) return (OPXSoundHandle){id};

    char path[OPX_PATH_MAX];
    if (!opx_project_resolve(&engine->project, OPX_DIR_AUDIO, relative, path, sizeof(path))) {
        fprintf(stderr, "[Opxium Assets] Bad sound path '%s' (must stay inside audio/)\n", relative);
        return OPX_INVALID_SOUND;
    }
    if (!exists(path)) {
        explain_missing("audio", relative, path);
        return OPX_INVALID_SOUND;
    }
    OPXSoundHandle sound = ahead ? opx_sound_load_ahead(engine->audio, path) : opx_sound_load(engine->audio, path, streaming);
    if (sound.id != OPX_INVALID_SOUND.id) opx_assetmap_add(&engine->soundCache, key, sound.id);
    return sound;
}

OPXSoundHandle opx_assets_sound(OpxiumEngine* engine, const char* relative) {
    return load_sound(engine, relative, false, false);
}

void opx_preload_sound(OpxiumEngine* engine, const char* relative) { load_sound(engine, relative, false, true); }

OPXSoundHandle opx_assets_music(OpxiumEngine* engine, const char* relative) {
    OPXSoundHandle music = load_sound(engine, relative, true, false);
    if (music.id != OPX_INVALID_SOUND.id) opx_sound_set_group(engine->audio, music, OPX_AUDIO_MUSIC);
    return music;
}
