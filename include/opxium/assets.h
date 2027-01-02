#ifndef OPXIUM_ASSETS_H
#define OPXIUM_ASSETS_H

#include "types.h"
#include "audio.h"
#include "tilemap_draw.h"
#include "art.h"

// Loads files from the project's standard folders and remembers them, so asking for the same
// file twice gives back the same handle instead of loading it again. Paths are relative to the
// folder: textures live under assets/, sounds under audio/. Everything is released at shutdown.
//
//     OPXArt*          hero = opx_assets_art(engine, "sprites/hero.aseprite");
//     OPXTextureHandle sky  = opx_assets_texture(engine, "sprites/sky.png");
//     OPXSoundHandle   coin = opx_assets_sound(engine, "sfx/coin.wav");
//
// While the game runs, art, textures, shaders and level files are read again whenever you save
// them, so you can draw and see it in the game at once. "hotReload": false in config/game.json
// turns that off.

#define OPX_ASSET_KEY_MAX 192

// ── Name -> handle table (the cache behind the loaders) ───────────────────────

typedef struct {
    char     key[OPX_ASSET_KEY_MAX];
    uint32_t value;
    uint32_t hash;   // of the key, so most entries are passed over without comparing text
} OPXAssetEntry;

// Grows as needed: there is no limit on how many names it holds. All zero is an empty table.
typedef struct {
    OPXAssetEntry* entries;
    int            count, capacity;
} OPXAssetMap;

bool opx_assetmap_find(const OPXAssetMap* map, const char* key, uint32_t* value);

// False if the key is too long or there is no memory. Adding an existing key replaces its value.
bool opx_assetmap_add(OPXAssetMap* map, const char* key, uint32_t value);
void opx_assetmap_free(OPXAssetMap* map);

// ── Art: pictures and animations ──────────────────────────────────────────────

// assets/<relative>: an Aseprite file, GIF, Piskel project, PNG, sprite sheet or a folder of
// pictures. art.h lists them and how to play the clips. Never returns NULL: if the file cannot be
// read it prints why and you get a pink square, which turns into the art once the file is there.
OPXArt* opx_assets_art(OpxiumEngine* engine, const char* relative);

// The same for a PNG that is a grid of cellW x cellH pixel frames with `spacing` pixels between
// them. Not needed if the name says it: characters_24x24.png.
OPXArt* opx_assets_sheet(OpxiumEngine* engine, const char* relative, int cellW, int cellH, int spacing);

// A picture typed in your C code. `name` is how you would ask for it again.
OPXArt* opx_assets_pixels(OpxiumEngine* engine, const char* name, const OPXPixelArt* source);

// Draws the player's frame standing at a point in the world (the middle of its bottom edge), with
// the engine's camera. Call it from your draw callback.
void opx_art_draw(OpxiumEngine* engine, const OPXArtPlayer* player, Vec3 feet, bool flipX);

// The same, ready to change: a tint, a shader, its params. Give it to opx_sprite_draw.
OPXSpriteDraw opx_art_world_sprite(const OpxiumEngine* engine, const OPXArtPlayer* player, Vec3 feet);

// Draws every layer of a character in step (OPXOutfit in art.h), standing at a point in the world
void opx_outfit_draw(OpxiumEngine* engine, const OPXOutfit* outfit, Vec3 feet, bool flipX);

// One layer of it, ready to change and give to opx_sprite_draw. False if there is nothing to draw.
bool opx_outfit_sprite(const OpxiumEngine* engine, const OPXOutfit* outfit, int slot, Vec3 feet, OPXSpriteDraw* out);

// Makes the art fit for the tiles of a map, which have to lie in a whole grid. Levels do this for
// their tiles; call it when you fill an OPXTileset with art yourself, before copying art->sheet.
void opx_assets_as_tiles(OpxiumEngine* engine, OPXArt* art);

// ── Shaders ───────────────────────────────────────────────────────────────────

// assets/shaders/<name>, for example "water.frag": a small GLSL program that colours a sprite's
// pixels. `make` compiles it. Put it on a sprite with sprite.shader = water. If it cannot be used
// this prints why and returns the plain shader. shaders/include/opxium.glsl says how to write one.
OPXShaderHandle opx_assets_shader(OpxiumEngine* engine, const char* name);

// ── Loaders ───────────────────────────────────────────────────────────────────

// assets/<relative>, a PNG. Returns OPX_INVALID_TEXTURE (and prints why) if it cannot be loaded.
OPXTextureHandle opx_assets_texture(OpxiumEngine* engine, const char* relative);

// A TTF or OTF font from assets/fonts/, for the fontId of a UI text:
//   hud->title = opx_assets_font(engine, "Title.ttf");
//   CLAY_TEXT(text, CLAY_TEXT_CONFIG({.fontId = hud->title, .fontSize = 32, ...}));
// Letters a font does not have are taken from the others, so adding a Japanese font is enough to make
// Japanese appear everywhere. Returns 0, the engine's own font, if the file cannot be used.
uint16_t opx_assets_font(OpxiumEngine* engine, const char* name);

// Loads a PNG and cuts it into a grid of tiles for opx_tilemap_draw. `spacing` is the gap in
// pixels between tiles (Kenney's "tilemap.png" sheets use 1, "tilemap_packed.png" uses 0).
bool opx_assets_tileset(OpxiumEngine* engine, const char* relative, int cellW, int cellH,
                        int spacing, OPXTileset* out);

// audio/<relative>: WAV, MP3, FLAC or OGG, decoded up front. Best for short effects.
OPXSoundHandle opx_assets_sound(OpxiumEngine* engine, const char* relative);

// audio/<relative>, streamed from disk while it plays. Best for long music.
OPXSoundHandle opx_assets_music(OpxiumEngine* engine, const char* relative);

// ── Used by the engine ────────────────────────────────────────────────────────

typedef enum { OPX_WATCH_TEXTURE, OPX_WATCH_ART, OPX_WATCH_SHADER, OPX_WATCH_PARTICLES } OPXWatchKind;

typedef struct {
    OPXWatchKind kind;
    char         name[OPX_ASSET_KEY_MAX];
    char         path[OPX_PATH_MAX];
    uint64_t     stamp;   // changes when the file does
    uint32_t     id;      // texture or shader
    OPXArt*      art;
    void*        style;   // OPXParticleStyle
} OPXAssetWatch;

// Reads whatever changed on disk since the last call again
void opx_assets_reload_changed(OpxiumEngine* engine);

// A number that changes when the file, or anything in the folder, does. 0 if it is not there.
uint64_t opx_assets_stamp(const char* path);

// The stamp of the files the current scene came from
uint64_t opx_assets_scene_stamp(const OpxiumEngine* engine);

// A style file kept by its name (particles.h)
typedef struct { char name[OPX_ASSET_KEY_MAX]; struct OPXParticleStyle* style; } OPXStyleEntry;

void opx_assets_free(OpxiumEngine* engine);

#endif // OPXIUM_ASSETS_H
