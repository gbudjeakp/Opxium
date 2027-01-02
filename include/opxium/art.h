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

// Something that happens on a frame: "hit" when the blow lands, "step" when a foot comes down.
// In Aseprite, write the word in the user data of a cel, or of a tag as "hit:4 step:2,6" (frames
// counted from 1 inside the tag; a word without a number is its first frame).
typedef struct {
    char name[OPX_ART_NAME_MAX];
    int  frame;
    bool fromCode;   // added with opx_art_add_event, so it outlives a reload of the file
} OPXArtEvent;

// A rectangle that belongs to frames, in pixels from the frame's top left: where a blow reaches, or
// where someone can be hurt. Aseprite's slices become these, one for each place a slice has.
typedef struct {
    char    name[OPX_ART_NAME_MAX];
    int     first, count;   // the frames it is there
    OPXRect rect;
    bool    fromCode;       // added with opx_art_add_box
} OPXArtBox;

typedef struct OPXArt {
    char        name[192];      // the file it came from, for messages
    int         frameW, frameH;
    int         frameCount;
    float*      durations;      // seconds, one per frame
    OPXArtClip* clips;
    int         clipCount;
    OPXArtEvent* events;
    int          eventCount;
    OPXArtBox*   boxes;
    int          boxCount;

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

// An event or a box for art whose file has none. `frame` and `first` are frame numbers of the art,
// from 0, as `make art` prints them. They are added to what the file has.
bool opx_art_add_event(OPXArt* art, const char* name, int frame);
bool opx_art_add_box(OPXArt* art, const char* name, int first, int count, OPXRect rect);

// NULL if there is no clip with this name. Upper and lower case are the same.
const OPXArtClip* opx_art_find_clip(const OPXArt* art, const char* name);

// Prints the size, the frames and the clips
void opx_art_print(const OPXArt* art);

// ── Playing ───────────────────────────────────────────────────────────────────

#define OPX_ART_STRETCHES 4
#define OPX_ART_EVENTS_KEPT 16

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
    bool    started;                  // the first frame's events have been given
    int     passed[OPX_ART_EVENTS_KEPT];   // events of the last update, as indexes in art->events
    int     passedCount;
    struct { int first, count; float seconds; } stretch[OPX_ART_STRETCHES];   // see opx_art_stretch
    int     stretchCount;
} OPXArtPlayer;

// Plays a clip by name, or every frame if `clip` is NULL. Does nothing if it is already playing,
// so call it every frame: opx_art_play(&p, hero, moving ? "walk" : "idle");
void opx_art_play(OPXArtPlayer* player, OPXArt* art, const char* clip);

// The same, but stops on the last frame and sets player->finished
void opx_art_play_once(OPXArtPlayer* player, OPXArt* art, const char* clip);

// Back to the first frame
void opx_art_restart(OPXArtPlayer* player);

void opx_art_update(OPXArtPlayer* player, float dt);

// Frames `first` to `first + count - 1` of the clip (from 0) take `seconds` together, each keeping
// its share: a wind-up that lasts as long as the attack says, whoever drew it. Call it after
// opx_art_play; it lasts until another clip plays. Up to OPX_ART_STRETCHES parts of a clip.
void opx_art_stretch(OPXArtPlayer* player, int first, int count, float seconds);

// The events the last update passed, in order (at most `most`; gives how many there were). Each is
// given once for every time its frame comes up, also when a slow computer skipped over the frame.
//     if (opx_art_event(&p, "hit")) strike();
int  opx_art_events(const OPXArtPlayer* player, const char** names, int most);
bool opx_art_event(const OPXArtPlayer* player, const char* name);
// Whether the clip has reached this event since it began (this time round): "may be cut short
// from here on"
bool opx_art_passed(const OPXArtPlayer* player, const char* name);

// The boxes with this name (NULL for all) on the frame shown now, turned round with flipX. They are
// measured from the feet, the middle of the frame's bottom edge, in pixels of the picture:
//     opx_rect_move(box, feet) is where it is in a world where a pixel is a unit.
// Gives how many there are; writes at most `most`.
int  opx_art_boxes(const OPXArtPlayer* player, const char* name, bool flipX, OPXRect* out, int most);

// Which frame to show now
int  opx_art_frame(const OPXArtPlayer* player);

// A sprite of the frame to show now, centred on a point of the screen. Change what you need and
// give it to opx_sprite_draw. For something standing in the world, opx_art_draw (assets.h) is easier.
OPXSpriteDraw opx_art_sprite(const OPXArtPlayer* player, float x, float y, float scale);

// ── States ────────────────────────────────────────────────────────────────────
// Which animation may follow which, written down once in a table. The game asks for a state; the
// table says whether it may.
//
//     static const OPXArtState STATES[] = {
//         {"idle"}, {"walk"}, {"run"},
//         {"attack", .once = true, .next = "idle"},
//         {"dash",   .once = true, .next = "idle"},
//     };
//     static const OPXArtChange CHANGES[] = {
//         {"idle", "walk"}, {"walk", "idle"},
//         {"walk", "run", .inStep = true},            // goes on with the same foot
//         {"idle", "attack"}, {"walk", "attack"},
//         {"attack", "dash", .after = "cancel"},      // only once the art's "cancel" event has passed
//         {NULL, "hurt"},                             // from anything
//     };
//     OPXArtMachine m = opx_art_machine(STATES, 5, CHANGES, 7);   // starts in the first state
//
//     if (opx_action_pressed(input, "dash")) opx_art_ask(&m, &player, "dash");
//     opx_art_machine_update(&m, &player, dt);        // instead of opx_art_update
//
// Give &outfit.player for a character in layers.

typedef struct {
    const char* name;
    const char* clip;     // NULL: the clip with the state's name
    bool        once;     // stop at the end, then go to `next` if there is one
    const char* next;
} OPXArtState;

typedef struct {
    const char* from;     // NULL: any state but `to` itself
    const char* to;
    const char* after;    // only once this event of the clip has passed; "end": once it is finished
    bool        inStep;   // go on as far into the clip as the last one was, instead of from its start
} OPXArtChange;

typedef struct {
    const OPXArtState*  states;
    int                 stateCount;
    const OPXArtChange* changes;
    int                 changeCount;
    int                 current;
    bool                playing;
} OPXArtMachine;

// The tables are not copied; they have to stay where they are
OPXArtMachine opx_art_machine(const OPXArtState* states, int stateCount, const OPXArtChange* changes, int changeCount);
// True if it is in that state now: it was already, or the table allows the change. A state only
// starts again from itself if the table has that change.
bool        opx_art_ask(OPXArtMachine* machine, OPXArtPlayer* player, const char* state);
bool        opx_art_may(const OPXArtMachine* machine, const OPXArtPlayer* player, const char* state);   // only asks
void        opx_art_force(OPXArtMachine* machine, OPXArtPlayer* player, const char* state);   // whatever the table says
void        opx_art_machine_update(OPXArtMachine* machine, OPXArtPlayer* player, float dt);
const char* opx_art_state(const OPXArtMachine* machine);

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
