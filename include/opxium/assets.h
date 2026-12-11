#ifndef OPXIUM_ASSETS_H
#define OPXIUM_ASSETS_H

#include "types.h"
#include "audio.h"
#include "tilemap_draw.h"

// Loads files from the project's standard folders and remembers them, so asking for the same
// file twice gives back the same handle instead of loading it again. Paths are relative to the
// folder: textures live under assets/, sounds under audio/. Everything is released at shutdown.
//
//     OPXTextureHandle hero = opx_assets_texture(engine, "sprites/hero.png");
//     OPXSoundHandle   coin = opx_assets_sound(engine, "sfx/coin.wav");

#define OPX_ASSET_KEY_MAX 192
#define OPX_ASSET_MAX     512

// ── Name -> handle table (the cache behind the loaders) ───────────────────────

typedef struct {
    char     key[OPX_ASSET_KEY_MAX];
    uint32_t value;
} OPXAssetEntry;

typedef struct {
    OPXAssetEntry entries[OPX_ASSET_MAX];
    int           count;
} OPXAssetMap;

bool opx_assetmap_find(const OPXAssetMap* map, const char* key, uint32_t* value);

// False if the table is full or the key is too long. Adding an existing key replaces its value.
bool opx_assetmap_add(OPXAssetMap* map, const char* key, uint32_t value);

// ── Loaders ───────────────────────────────────────────────────────────────────

// assets/<relative>, a PNG. Returns OPX_INVALID_TEXTURE (and prints why) if it cannot be loaded.
OPXTextureHandle opx_assets_texture(OpxiumEngine* engine, const char* relative);

// Loads a PNG and cuts it into a grid of tiles for opx_tilemap_draw. `spacing` is the gap in
// pixels between tiles (Kenney's "tilemap.png" sheets use 1, "tilemap_packed.png" uses 0).
bool opx_assets_tileset(OpxiumEngine* engine, const char* relative, int cellW, int cellH,
                        int spacing, OPXTileset* out);

// audio/<relative>: WAV, MP3, FLAC or OGG, decoded up front. Best for short effects.
OPXSoundHandle opx_assets_sound(OpxiumEngine* engine, const char* relative);

// audio/<relative>, streamed from disk while it plays. Best for long music.
OPXSoundHandle opx_assets_music(OpxiumEngine* engine, const char* relative);

#endif // OPXIUM_ASSETS_H
