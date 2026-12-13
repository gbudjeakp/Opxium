#ifndef OPXIUM_ART_INTERNAL_H
#define OPXIUM_ART_INTERNAL_H

#include "opxium/art.h"
#include <stddef.h>

// The largest picture made from all the frames. Every GPU that runs Vulkan takes at least 4096;
// the ones games are played on take 16384.
#define OPX_ART_MAX_SHEET 8192

// Frames being collected before they are packed into one picture. Each is its own size.
typedef struct {
    int            w, h;
    float          seconds;
    unsigned char* rgba;     // owned
} OPXRawFrame;

typedef struct {
    const char* name;        // for messages
    OPXRawFrame* frames;
    int          frameCount, frameCap;
    OPXArtClip*  clips;
    int          clipCount, clipCap;
} OPXRawArt;

// Takes over `rgba`, even when it fails
bool opx_raw_add_frame(OPXRawArt* raw, int w, int h, float seconds, unsigned char* rgba);
bool opx_raw_add_clip(OPXRawArt* raw, const char* name, size_t nameLength, int first, int count,
                      OPXArtDirection direction, bool once);
void opx_raw_free(OPXRawArt* raw);

// Puts every frame into one picture. Frames smaller than the largest stand on the bottom edge, in
// the middle, so a character's feet stay in one place.
bool opx_raw_pack(OPXRawArt* raw, OPXArt* art);

bool opx_aseprite_read(OPXRawArt* raw, const unsigned char* data, size_t size);

#endif // OPXIUM_ART_INTERNAL_H
