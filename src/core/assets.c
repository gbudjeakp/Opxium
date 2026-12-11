#include "opxium/assets.h"
#include "opxium/engine.h"
#include <stdio.h>
#include <string.h>

bool opx_assetmap_find(const OPXAssetMap* map, const char* key, uint32_t* value) {
    for (int i = 0; i < map->count; i++) {
        if (strcmp(map->entries[i].key, key) == 0) {
            if (value) *value = map->entries[i].value;
            return true;
        }
    }
    return false;
}

bool opx_assetmap_add(OPXAssetMap* map, const char* key, uint32_t value) {
    if (strlen(key) >= OPX_ASSET_KEY_MAX) return false;
    for (int i = 0; i < map->count; i++) {
        if (strcmp(map->entries[i].key, key) == 0) {
            map->entries[i].value = value;
            return true;
        }
    }
    if (map->count >= OPX_ASSET_MAX) return false;
    snprintf(map->entries[map->count].key, OPX_ASSET_KEY_MAX, "%s", key);
    map->entries[map->count].value = value;
    map->count++;
    return true;
}

OPXTextureHandle opx_assets_texture(OpxiumEngine* engine, const char* relative) {
    if (!engine->spritesReady) {
        fprintf(stderr, "[Opxium Assets] Cannot load %s: the sprite renderer is not running\n", relative);
        return OPX_INVALID_TEXTURE;
    }

    uint32_t id;
    if (opx_assetmap_find(&engine->textureCache, relative, &id)) return (OPXTextureHandle){id};

    char path[OPX_PATH_MAX];
    if (!opx_project_resolve(&engine->project, OPX_DIR_ASSETS, relative, path, sizeof(path))) {
        fprintf(stderr, "[Opxium Assets] Bad texture path '%s' (must stay inside assets/)\n", relative);
        return OPX_INVALID_TEXTURE;
    }
    OPXTextureHandle tex = opx_texture_load(&engine->sprites, path);
    if (tex.id != OPX_INVALID_TEXTURE.id) opx_assetmap_add(&engine->textureCache, relative, tex.id);
    return tex;
}

bool opx_assets_tileset(OpxiumEngine* engine, const char* relative, int cellW, int cellH,
                        int spacing, OPXTileset* out) {
    OPXTextureHandle tex = opx_assets_texture(engine, relative);
    int w, h;
    if (tex.id == OPX_INVALID_TEXTURE.id || !opx_texture_size(&engine->sprites, tex, &w, &h)) return false;

    out->texture = tex;
    out->sheet   = opx_sheet_make(w, h, cellW, cellH, spacing);
    if (opx_sheet_frame_count(&out->sheet) <= 0) {
        fprintf(stderr, "[Opxium Assets] %s (%dx%d) does not fit %dx%d tiles\n", relative, w, h, cellW, cellH);
        return false;
    }
    return true;
}

static OPXSoundHandle load_sound(OpxiumEngine* engine, const char* relative, bool streaming) {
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
    OPXSoundHandle sound = opx_sound_load(engine->audio, path, streaming);
    if (sound.id != OPX_INVALID_SOUND.id) opx_assetmap_add(&engine->soundCache, key, sound.id);
    return sound;
}

OPXSoundHandle opx_assets_sound(OpxiumEngine* engine, const char* relative) {
    return load_sound(engine, relative, false);
}

OPXSoundHandle opx_assets_music(OpxiumEngine* engine, const char* relative) {
    return load_sound(engine, relative, true);
}
