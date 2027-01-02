#ifndef OPXIUM_LOADING_H
#define OPXIUM_LOADING_H

#include "types.h"

// Reading pictures while the game goes on. Ask early for what the next place needs; a second thread
// reads the files, and the engine hands a little to the GPU each frame. When the game then asks for
// the same file with opx_assets_art, _sheet or _texture, it is there at once. One that is asked for
// before it is ready is waited for, so nothing can go wrong, only slower.
//
//   opx_preload_scene(engine, "tower");            // its tiles
//   opx_preload_art(engine, "bosses/giant.aseprite");
//   if (opx_loading(engine)) opx_ui_progress(opx_loading_progress(engine));
//
// opx_fade_to_scene stays dark until everything asked for is ready, so a door can be:
//
//   opx_preload_scene(engine, "tower");  opx_fade_to_scene(engine, "tower", 0.6f);

void opx_preload_art(OpxiumEngine* engine, const char* relative);       // for opx_assets_art
void opx_preload_sheet(OpxiumEngine* engine, const char* relative, int cellW, int cellH, int spacing);   // for opx_assets_sheet
void opx_preload_texture(OpxiumEngine* engine, const char* relative);   // for opx_assets_texture
// For opx_assets_sound. Played before it is ready it starts a little late. Not counted in opx_loading.
void opx_preload_sound(OpxiumEngine* engine, const char* relative);
// The tiles of a level written in C, or of scenes/<name>.json (not of maps from Tiled and LDtk)
void opx_preload_scene(OpxiumEngine* engine, const char* name);

bool  opx_loading(const OpxiumEngine* engine);            // something is not ready yet
float opx_loading_progress(const OpxiumEngine* engine);   // 0 to 1, of all since nothing was being loaded

// ── Used by the engine ────────────────────────────────────────────────────────
struct OPXArt;
struct OPXLoader;
void opx_loader_update(OpxiumEngine* engine);
void opx_loader_free(OpxiumEngine* engine);

#endif // OPXIUM_LOADING_H
