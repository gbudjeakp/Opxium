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
    char*          file;     // in a folder, the name of the file it came from; owned
} OPXRawFrame;

typedef struct {
    const char* name;        // for messages
    OPXRawFrame* frames;
    int          frameCount, frameCap;
    OPXArtClip*  clips;
    int          clipCount, clipCap;
    OPXArtEvent* events;
    int          eventCount, eventCap;
    OPXArtBox*   boxes;
    int          boxCount, boxCap;
    bool         grid;       // do not trim: cut as it was told to, or for tiles
} OPXRawArt;

// What `opxium share` leaves in a folder instead of its pictures (see tools/pack_art.c)
#define OPX_ART_PACKED "_packed"

// Reads a file or folder into frames and clips, without packing them
bool opx_raw_read(OPXRawArt* raw, const char* path, OPXArtCut cut);

// Takes over `rgba`, even when it fails
bool opx_raw_add_frame(OPXRawArt* raw, int w, int h, float seconds, unsigned char* rgba);
bool opx_raw_add_clip(OPXRawArt* raw, const char* name, size_t nameLength, int first, int count,
                      OPXArtDirection direction, bool once);
bool opx_raw_add_event(OPXRawArt* raw, const char* name, size_t nameLength, int frame);
bool opx_raw_add_box(OPXRawArt* raw, const char* name, size_t nameLength, int first, int count, OPXRect rect);
void opx_raw_free(OPXRawArt* raw);

// Puts every frame into one picture, trimmed unless raw->grid or it would save little. Frames smaller than the largest stand on the bottom edge, in
// the middle, so a character's feet stay in one place.
bool opx_raw_pack(OPXRawArt* raw, OPXArt* art);

// Called by the game's thread before another one starts reading art, and after it has ended
void opx_art_reading_ahead(bool on);

bool opx_aseprite_read(OPXRawArt* raw, const unsigned char* data, size_t size);

#endif // OPXIUM_ART_INTERNAL_H
