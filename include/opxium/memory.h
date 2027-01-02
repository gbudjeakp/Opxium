#ifndef OPXIUM_MEMORY_H
#define OPXIUM_MEMORY_H

#include "types.h"
#include <stddef.h>

// What the pictures take on the graphics card. F3 shows the total, and the console's `memory` the largest.
// "pictureMemory": 256 in config/game.json warns you once when they go over 256 MB.
//
// Small pictures share atlas pages of up to 16 MB, which are counted whole. A picture too large for one
// takes 4 bytes a pixel; as a .dds file (BC1, BC3 or BC7, made with a tool such as texconv or Compressonator)
// and loaded with opx_assets_texture it takes 1 or half a byte, on graphics cards that can read those.

typedef struct { char name[64]; size_t bytes; int width, height; } OPXPictureSize;

typedef struct {
    size_t        bytes;          // all pictures
    size_t        pages;          // of them, atlas pages
    int           pictures;       // of OPX_MAX_TEXTURES
    OPXPictureSize largest[8];     // those with an image of their own, or the most room in a page
    int           largestCount;
} OPXPictureMemory;

OPXPictureMemory opx_picture_memory(const OpxiumEngine* engine);

void opx_memory_check(OpxiumEngine* engine);   // the engine calls this

#endif // OPXIUM_MEMORY_H
