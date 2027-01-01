#ifndef OPXIUM_SPRITE_H
#define OPXIUM_SPRITE_H

#include "math.h"
#include <stdbool.h>

// Sprite sheets and animation. Pure data and maths: nothing here touches the GPU, so it can be
// used (and tested) without a window.

// OPXRect, a rectangle, is in math.h with what can be done with it

// ── Sprite sheet ──────────────────────────────────────────────────────────────
// A texture cut into a grid of equal cells. Frames are numbered left to right, then top to
// bottom, starting at 0.

typedef struct {
    int cellW, cellH;   // size of one frame in pixels
    int columns, rows;  // how many frames across and down
    int spacing;        // pixels between cells (Kenney's "tilemap.png" sheets use 1)
    int margin;         // pixels around the outside, before the first cell
} OPXSpriteSheet;

// Works out the grid for a texture of textureW x textureH pixels
OPXSpriteSheet opx_sheet_make(int textureW, int textureH, int cellW, int cellH, int spacing);
// The same for a sheet with an empty border of `margin` pixels round the outside
OPXSpriteSheet opx_sheet_make_margin(int textureW, int textureH, int cellW, int cellH, int spacing, int margin);

int     opx_sheet_frame_count(const OPXSpriteSheet* sheet);

// Pixel rectangle of a frame. An out-of-range index gives an empty rectangle.
OPXRect opx_sheet_frame(const OPXSpriteSheet* sheet, int index);

// ── Trimmed sheets ────────────────────────────────────────────────────────────
// Most animation frames are mostly empty. A trimmed sheet keeps only the part of each frame that
// has something in it, and frames that look the same once. The grid stays as if nothing was
// left out, so frames are still numbered, measured and turned the same way; only the renderer
// needs to know where the pixels really are.

typedef struct {
    int x, y;        // where the kept part is in the picture
    int w, h;        // its size; 0 for an empty frame
    int left, top;   // where it belongs in the frame
} OPXTrimmedFrame;

// For a part of the grid (`src`, in one frame): `from` is where its pixels would be in the picture
// if nothing had been left out, and `kept` the part of that which is really there. What is in
// `from` but not in `kept` is see-through.
void opx_sheet_trimmed(const OPXSpriteSheet* sheet, const OPXTrimmedFrame* frames, int count,
                       OPXRect src, OPXRect* from, OPXRect* kept);

// ── Animation ─────────────────────────────────────────────────────────────────
// A clip is a run of consecutive frames in a sheet. An animator plays one clip.

typedef struct {
    int   first;  // first frame index in the sheet
    int   count;  // number of frames
    float fps;    // frames per second
    bool  loop;   // wrap around, or stop on the last frame
} OPXAnimClip;

typedef struct {
    OPXAnimClip clip;
    float       time;      // seconds since the clip started
    bool        finished;  // true once a non-looping clip reaches its last frame
} OPXAnimator;

OPXAnimClip opx_anim_clip(int first, int count, float fps, bool loop);

// Starts a clip. Does nothing if the same clip is already playing, so you can call it
// every frame ("play walk while the arrow key is held") without restarting the animation.
void opx_anim_play(OPXAnimator* anim, OPXAnimClip clip);

// Advances the animation by dt seconds
void opx_anim_update(OPXAnimator* anim, float dt);

// Sheet frame index to draw right now
int  opx_anim_frame(const OPXAnimator* anim);

#endif // OPXIUM_SPRITE_H
