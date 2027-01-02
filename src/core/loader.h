#ifndef OPXIUM_LOADER_H
#define OPXIUM_LOADER_H

#include "opxium/engine.h"

// Between loader.c and assets.c

// Something asks for a file that may be on its way: waits for it and hands it over. False if it is not.
bool opx_loader_claim_art(OpxiumEngine* engine, const char* relative, OPXArtCut cut);
bool opx_loader_claim_texture(OpxiumEngine* engine, const char* relative);

// assets.c: takes what the other thread has read, as if it had been loaded the usual way
bool opx_assets_has_art(const OpxiumEngine* engine, const char* relative, OPXArtCut cut);
bool opx_assets_path(const OpxiumEngine* engine, const char* relative, char* path, size_t capacity);
void opx_assets_take_art(OpxiumEngine* engine, const char* relative, const char* path, OPXArtCut cut, OPXArt* read);
void opx_assets_take_texture(OpxiumEngine* engine, const char* relative, const char* path, int width, int height, const unsigned char* rgba);

#endif
