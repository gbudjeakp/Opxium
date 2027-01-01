#ifndef OPXIUM_ART_H
#define OPXIUM_ART_H

#include "sprite.h"
#include "sprite_renderer.h"

// Art is a picture or an animation, whatever file it came from: the frames, how long each one
// is shown, and named clips ("idle", "walk") that play a run of them.
//
// What can be loaded (see opx_assets_art in assets.h):
//
//   hero.aseprite, hero.ase   Aseprite's own file: frames, timings and tags (tags become clips)
//   hero.gif                  an animated GIF with its timings
//   hero.piskel               a Piskel project (piskelapp.com)
//   hero.png                  one picture, unless one of these says how it is cut:
//       hero.json beside it     Aseprite's "Export Sprite Sheet" or TexturePacker JSON
//       run_strip8.png          8 frames side by side
//       tiles_16x16.png         a grid of 16x16 frames ("Run (32x32).png" works too)
//   hero/                     a folder: run_1.png, run_2.png, ... become the clip "run", and
//                             Run.png, Idle.png, ... become a clip each. `opxium share` packs the
//                             numbered kind in one picture for players; your code stays the same
//   OPXPixelArt               a picture typed into your C code, no file at all
//
// Reading the files needs no window or GPU, so it can be used (and tested) on its own.

#define OPX_ART_NAME_MAX  48
#define OPX_ART_MAX_FRAMES 4096

typedef enum {
    OPX_ART_FORWARD,
    OPX_ART_REVERSE,
    OPX_ART_PINGPONG,   // there and back again: 0 1 2 1 0 1 2 ...
} OPXArtDirection;

typedef struct {
    char            name[OPX_ART_NAME_MAX];
    int             first, count;
    OPXArtDirection direction;
    bool            once;       // stop on the last frame instead of going round
    bool            fromCode;   // added with opx_art_clip, so it outlives a reload of the file
    float           fps;        // plays at this speed instead of the frames' own timings; 0 = their own
} OPXArtClip;

// How to cut a PNG that does not say it itself. All zero: work it out from the file.
typedef struct { int cellW, cellH, spacing; } OPXArtCut;

typedef struct OPXArt {
    char        name[192];      // the file it came from, for messages
    int         frameW, frameH;
    int         frameCount;
    float*      durations;      // seconds, one per frame
    OPXArtClip* clips;
    int         clipCount;

    // Every frame is in one picture, cut by `sheet`. When much of it would be empty or the same,
    // only the parts of the frames with something in them are kept, each once, and `trimmed` says
    // where. Drawing by `sheet` works the same either way; to read a pixel use opx_art_pixel.
    OPXSpriteSheet   sheet;
    int              sheetW, sheetH;   // the size of the grid
    OPXTrimmedFrame* trimmed;          // one per frame, or NULL: the picture is the whole grid
    int              imageW, imageH;   // the size of the picture
    unsigned char*   pixels;    // the picture, RGBA; released once it is on the GPU
    OPXTextureHandle texture;   // OPX_INVALID_TEXTURE until the engine uploads it

    int         generation;     // goes up every time the file is read again
    bool        warned;         // already said that a clip is missing
    bool        missing;        // the file could not be read; this is a pink square standing in for it
    bool        whole;          // never trimmed, because it is used for tiles
    OPXArtCut   cut;            // how it was asked to be cut
} OPXArt;

// ── Reading ───────────────────────────────────────────────────────────────────

// Reads a file or folder. Prints why and returns false if it cannot be used.
bool opx_art_load(OPXArt* art, const char* path, OPXArtCut cut);
// The same, and never trimmed: the picture is the grid of `sheet`, as the tiles of a map need it
bool opx_art_load_whole(OPXArt* art, const char* path, OPXArtCut cut);
void opx_art_free(OPXArt* art);

// The RGBA bytes of a pixel of a frame, NULL if nothing is kept there (it is see-through) or the
// pixels are on the GPU already
const unsigned char* opx_art_pixel(const OPXArt* art, int frame, int x, int y);

// Whether there is art at this path: a file, a folder, or a picture `opxium share` has packed
bool opx_art_exists(const char* path);

// The pixels of a PNG, also of one that has been packed. Free them with free(); NULL if it cannot
// be read.
unsigned char* opx_art_read_png(const char* path, int* width, int* height);

// Lets go of the packed picture kept in memory for the next file from the same folder
void opx_art_forget_packed(void);

// A picture typed as text. Each character is a pixel; '.' and ' ' are see-through.
//
//     static const OPXPixelArt COIN = {
//         .rows   = { ".oo.",
//                     "oOOo",
//                     "oOOo",
//                     ".oo." },
//         .colors = { {'o', 0xB8860B}, {'O', 0xFFD700} },
//     };
//
// For an animation, put the frames under each other and say how tall one is with `frameH`.
#define OPX_PIXEL_MAX_ROWS   256
#define OPX_PIXEL_MAX_COLORS 32
#define OPX_PIXEL_MAX_CLIPS  16

typedef struct {
    const char* rows[OPX_PIXEL_MAX_ROWS];
    int         frameH;                                   // rows per frame; 0 = one frame
    float       fps;                                      // 0 = 8 frames a second
    struct { char symbol; uint32_t rgb; } colors[OPX_PIXEL_MAX_COLORS];   // 0xRRGGBB
    struct { const char* name; int first, count; } clips[OPX_PIXEL_MAX_CLIPS];
} OPXPixelArt;

bool opx_art_from_pixels(OPXArt* art, const char* name, const OPXPixelArt* source);

// ── Clips ─────────────────────────────────────────────────────────────────────

// Names a run of frames, for art whose file has no names of its own. fps 0 keeps the timings
// the file has. Adding a name again replaces it.
bool opx_art_clip(OPXArt* art, const char* name, int first, int count, float fps);

// NULL if there is no clip with this name. Upper and lower case are the same.
const OPXArtClip* opx_art_find_clip(const OPXArt* art, const char* name);

// Prints the size, the frames and the clips
void opx_art_print(const OPXArt* art);

// ── Playing ───────────────────────────────────────────────────────────────────

// One thing playing an animation. Many players can share the same art.
typedef struct {
    OPXArt* art;
    char    clip[OPX_ART_NAME_MAX];   // "" plays every frame
    int     first, count;             // looked up from the clip
    OPXArtDirection direction;
    bool    once;
    float   fps;
    int     step;                     // how far through the clip
    float   time;                     // seconds this frame has been shown
    bool    finished;                 // a clip that plays once has reached its end
    int     generation;
} OPXArtPlayer;

// Plays a clip by name, or every frame if `clip` is NULL. Does nothing if it is already playing,
// so call it every frame: opx_art_play(&p, hero, moving ? "walk" : "idle");
void opx_art_play(OPXArtPlayer* player, OPXArt* art, const char* clip);

// The same, but stops on the last frame and sets player->finished
void opx_art_play_once(OPXArtPlayer* player, OPXArt* art, const char* clip);

// Back to the first frame
void opx_art_restart(OPXArtPlayer* player);

void opx_art_update(OPXArtPlayer* player, float dt);

// Which frame to show now
int  opx_art_frame(const OPXArtPlayer* player);

// A sprite of the frame to show now, centred on a point of the screen. Change what you need and
// give it to opx_sprite_draw. For something standing in the world, opx_art_draw (assets.h) is easier.
OPXSpriteDraw opx_art_sprite(const OPXArtPlayer* player, float x, float y, float scale);

// ── A character in layers ─────────────────────────────────────────────────────
// A body, armour, hair and a sword as pictures of their own, drawn over each other in step. Ten
// bodies and ten armours are then twenty animations and not a hundred.
//
//     enum { BODY, ARMOUR, HAIR };                          // drawn in this order
//     opx_outfit_wear(&hero, BODY,   bodyArt,  0xFFFFFF);
//     opx_outfit_wear(&hero, ARMOUR, steelArt, 0xFFFFFF);
//     opx_outfit_wear(&hero, HAIR,   hairArt,  0xC04020);   // white hair, tinted red
//     opx_outfit_play(&hero, moving ? "walk" : "idle");
//     opx_outfit_update(&hero, dt);
//     opx_outfit_draw(engine, &hero, feet, facingLeft);     // in .draw (assets.h)
//
// The first slot that is worn sets the pace. The others show the same step of their own clip with
// the same name. One that has clips but not this one is not drawn (a shield while swimming); one
// without any clips follows by frame number, and a single picture is always shown.

#define OPX_OUTFIT_SLOTS 12

typedef struct {
    OPXArtPlayer player;   // the first slot's; player.finished works as for any other
    struct {
        OPXArt*  art;      // NULL: nothing in this slot
        uint32_t rgb;      // tint, 0xRRGGBB
        bool     hidden;   // worn, but not drawn now
    } slots[OPX_OUTFIT_SLOTS];
} OPXOutfit;

// Puts art in a slot, or empties it with NULL. An animation that is playing goes on where it was.
// False if there is no such slot.
bool opx_outfit_wear(OPXOutfit* outfit, int slot, OPXArt* art, uint32_t rgb);

// As opx_art_play, opx_art_play_once and opx_art_update
void opx_outfit_play(OPXOutfit* outfit, const char* clip);
void opx_outfit_play_once(OPXOutfit* outfit, const char* clip);
void opx_outfit_update(OPXOutfit* outfit, float dt);

// Which frame of the art in this slot to show now, -1 for none
int  opx_outfit_frame(const OPXOutfit* outfit, int slot);

#endif // OPXIUM_ART_H
