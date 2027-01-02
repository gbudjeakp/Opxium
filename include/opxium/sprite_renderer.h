#ifndef OPXIUM_SPRITE_RENDERER_H
#define OPXIUM_SPRITE_RENDERER_H

#include "types.h"
#include "math.h"
#include "sprite.h"

#define OPX_MAX_TEXTURES        1024
#define OPX_MAX_SPRITES         4096    // room made at the start; it grows when more are drawn
#define OPX_SPRITE_FRAMES       2   // frames in flight
#define OPX_MAX_SHADERS         32

typedef struct OPXTextureHandle { uint32_t id; } OPXTextureHandle;
#define OPX_INVALID_TEXTURE ((OPXTextureHandle){UINT32_MAX})

// How the pixels of a sprite are worked out. {0} is the plain one that just shows the texture.
typedef struct OPXShaderHandle { uint32_t id; } OPXShaderHandle;
#define OPX_DEFAULT_SHADER ((OPXShaderHandle){0})

// Layers are drawn in this order; within a layer, sprites with a smaller `depth` are drawn first
// (so they end up behind). Sprites that tie keep the order they were submitted in.
enum {
    OPX_LAYER_GROUND  = 0,  // tiles
    OPX_LAYER_OBJECTS = 1,  // characters, items, anything that should sort by depth
    OPX_LAYER_OVERLAY = 2,  // effects drawn over everything in the world
};

// How a sprite goes over what is behind it. Shaders of your own used with MULTIPLY, SCREEN or
// SUBTRACT should end with `color = opx_blended(color);`, or their soft edges come out wrong.
typedef enum {
    OPX_BLEND_ALPHA,      // covers it
    OPX_BLEND_ADD,        // adds its light: fire, sparks (the same as .glow = true)
    OPX_BLEND_MULTIPLY,   // darkens it, white changes nothing: shadows, smoke, ink
    OPX_BLEND_SCREEN,     // lightens it softly, never past white: mist, a pale light
    OPX_BLEND_SUBTRACT,   // takes its light away: black lightning, a hole of darkness
    OPX_BLEND_COUNT
} OPXBlend;

// One sprite to draw this frame. Build it with opx_sprite() and change what you need.
typedef struct {
    OPXTextureHandle texture;
    OPXRect  src;          // part of the texture to draw, in pixels
    Vec2     pos;          // where `origin` lands on screen, in logical pixels
    Vec2     size;         // on-screen size in pixels
    Vec2     origin;       // pivot inside the sprite, 0..1 ((0.5, 1) = bottom centre, for feet)
    float    rotation;     // radians, clockwise on screen, around the origin
    uint8_t  color[4];     // tint, RGBA 0..255 (255 = unchanged)
    bool     flipX, flipY;
    bool     glow;         // adds its light to what is behind it instead of covering it
    bool     solid;        // all of it in the colour `color`, only its shape is left: a flash when hit,
                           // someone seen through a wall (plain shader only)
    OPXBlend blend;        // other ways to do that
    int      layer;
    float    depth;
    OPXShaderHandle shader;     // see opx_assets_shader in assets.h; {0} = the plain one
    float    params[4];         // four numbers for the shader, opx_params in the GLSL
} OPXSpriteDraw;

// Small pictures are packed together into big shared textures, atlas pages, so sprites with
// different pictures can still be drawn in one go. A texture in a page has no image of its own:
// `set` is its page's, and it sits at (atlasX, atlasY) in it.
#define OPX_ATLAS_SIZE      2048   // pixels across a page
#define OPX_ATLAS_FIRST     1024   // across the first page: small games need no more (4 MB, not 16)
#define OPX_ATLAS_MAX_PAGES 16
#define OPX_ATLAS_LARGEST   512    // pictures bigger than this either way get their own texture
#define OPX_ATLAS_SHELVES   128

typedef struct {
    bool     used;
    int      width, height;    // the pixels it has
    int      gridW, gridH;     // of a trimmed texture: its size as if nothing was left out
    OPXSpriteSheet   sheet;    // for a trimmed texture, its grid and where each frame's pixels are
    OPXTrimmedFrame* trimmed;  // NULL for any other
    int              trimmedCount;
    VkImage         image;     // VK_NULL_HANDLE for a texture in an atlas page
    VkDeviceMemory  memory;
    VkImageView     view;
    VkDescriptorSet set;
    int      page;             // 1 + its atlas page; 0 for a texture with its own image
    int      atlasX, atlasY;   // where its pixels start in the page
    size_t   bytes;            // of a compressed one; 0: 4 a pixel
} OPXTexture;

typedef struct {
    bool            used;
    VkImage         image;
    VkDeviceMemory  memory;
    VkImageView     view;
    VkDescriptorSet set;
    int             live;                       // textures in it; at 0 it is emptied for reuse
    int             shelfCount;
    struct { int y, height, x; } shelves[OPX_ATLAS_SHELVES];   // rows that pictures are put along
    int             top;                        // the first row of pixels no shelf has taken
    int             size;                       // pixels across: OPX_ATLAS_FIRST or OPX_ATLAS_SIZE
} OPXAtlasPage;

// ── Tiles kept on the GPU ─────────────────────────────────────────────────────
// A map is cut into chunks of OPX_TILE_CHUNK x OPX_TILE_CHUNK tiles. Each chunk's tile images are
// put in a GPU buffer once, and drawn from there every frame until the tiles in it change; the
// GPU works out where they go from the camera. tilemap_draw.c uses this; a game does not need to.
#define OPX_TILE_CHUNK       32
#define OPX_TILE_CHUNKS_KEPT 1024

typedef struct {
    float x, y, level, frame;   // tile x and y, height level, frame in the sheet
    float frames, fps;          // animation (frames 0 or 1: none)
    float shade;                // 0 to 1, in the light the screen takes
    float unused;
} OPXTileInstance;

typedef struct { uint32_t first, count, shader; } OPXTileRun;   // tiles in a row with one shader

typedef struct {
    bool            used;
    const void*     owner;      // the map it belongs to
    int             cx, cy;
    uint64_t        hash;       // of every tile and setting it was made from
    uint64_t        lastFrame;  // when it was last drawn, to find which to let go
    VkBuffer        buffer;
    VkDeviceMemory  memory;
    uint32_t        count;
    OPXTileRun*     runs;
    int             runCount;
} OPXTileChunk;

// How the tiles of one map are drawn from its tileset, with the camera it is seen through
typedef struct {
    OPXTextureHandle texture;
    int   columns, cellW, cellH, spacing, margin, frameCount;
    float tileSize, heightScale;   // heightScale 0 for a flat map
    Vec2  camera, middle;          // middle: the middle of the screen, with the camera shaking
    float zoom;
} OPXTileLook;

#define OPX_MAX_VIEWS 4

typedef struct OPXSpriteRenderer {
    VkDevice         device;
    VkPhysicalDevice physicalDevice;
    VkQueue          queue;
    VkCommandPool    commandPool;

    VkSampler             sampler;
    VkDescriptorSetLayout descriptorLayout;
    VkDescriptorPool      descriptorPool;
    VkPipelineLayout      pipelineLayout;
    VkPipeline            pipelines[OPX_MAX_SHADERS];   // by shader handle; 0 is the plain one
    VkPipeline            glowPipelines[OPX_MAX_SHADERS];   // the same shaders, for sprites that glow
    VkPipeline            blendPipelines[OPX_MAX_SHADERS][OPX_BLEND_COUNT];   // and the other ways, made when first used
    VkRenderPass          renderPass;
    char                  vertPath[1024];

    VkBuffer       vertexBuffers[OPX_SPRITE_FRAMES];
    VkDeviceMemory vertexMemory[OPX_SPRITE_FRAMES];
    void*          mapped[OPX_SPRITE_FRAMES];
    uint32_t       vertexCapacity[OPX_SPRITE_FRAMES];   // sprites each buffer has room for

    OPXTexture       textures[OPX_MAX_TEXTURES];
    OPXTextureHandle whiteTexture;  // 1x1 white, used by opx_sprites_rect
    OPXAtlasPage     pages[OPX_ATLAS_MAX_PAGES];
    bool             atlasOff;      // every texture gets its own image (OPXIUM_ATLAS=0)

    // Parts of the window with a camera each (split screen). The first is the whole window.
    struct { OPXRect part; uint32_t sprites, tiles; } views[OPX_MAX_VIEWS + 1];   // where each begins in the queues
    int            viewCount;

    OPXSpriteDraw* drawQueue;       // sprites submitted this frame
    uint32_t       count;
    uint32_t       capacity;        // of drawQueue; it grows
    void*          sortScratch;     // kept between frames so sorting allocates nothing
    uint32_t       sortCapacity;
    float          srgbTable[256];  // colour byte to linear light, for sRGB screens
    uint32_t       drawn, culled, drawCalls;   // last frame's counts, for engine->stats
    uint32_t       tilesDrawn;      // of them, tiles drawn from chunks kept on the GPU

    // Tiles kept on the GPU (see above)
    char           tileVertPath[1024];
    char*          shaderPaths[OPX_MAX_SHADERS];        // to make the tile version of a shader
    VkPipeline     tilePipelines[OPX_MAX_SHADERS];      // made the first time a shader draws tiles
    bool           tilesOff;                           // OPXIUM_GPU_TILES=0, or no tile shader
    OPXTileChunk   chunks[OPX_TILE_CHUNKS_KEPT];
    struct OPXTileDrawItem* tileQueue;                 // chunks to draw this frame
    uint32_t       tileQueueCount, tileQueueCapacity;
    struct { VkBuffer buffer; VkDeviceMemory memory; uint64_t frame; }* graveyard;   // freed when unused
    uint32_t       graveCount, graveCapacity;
    uint64_t       frameCounter;
    uint32_t       culledNow;       // off the screen so far this frame: opx_sprite_draw drops them
    uint32_t       frame;
    float          time;            // seconds since the start, for shaders and animated tiles
    float          screenWidth, screenHeight;
    bool           srgbTarget;
    const char*    loading;         // the file being read, for messages
} OPXSpriteRenderer;

OpxiumResult opx_sprites_create(OPXSpriteRenderer* r, VkDevice device, VkPhysicalDevice physicalDevice,
                                VkQueue queue, VkCommandPool commandPool, VkRenderPass renderPass,
                                VkFormat swapchainFormat, const char* vertSpvPath,
                                const char* fragSpvPath);
void opx_sprites_destroy(OPXSpriteRenderer* r);

// ── Textures ──────────────────────────────────────────────────────────────────

// Loads a PNG from a file path. Returns OPX_INVALID_TEXTURE if it cannot be read or decoded.
// Most games should use opx_assets_texture() instead, which resolves paths inside assets/.
OPXTextureHandle opx_texture_load(OPXSpriteRenderer* r, const char* path);

// The same for a compressed picture: a .dds file with BC1, BC3 or BC7 in it. It is never in an atlas page.
OPXTextureHandle opx_texture_load_dds(OPXSpriteRenderer* r, const char* path);

// Creates a texture from width * height RGBA pixels (4 bytes each)
OPXTextureHandle opx_texture_create(OPXSpriteRenderer* r, int width, int height, const unsigned char* rgba);

// Puts a new picture, of any size, in a texture that is already in use. The handle stays the same.
bool opx_texture_replace(OPXSpriteRenderer* r, OPXTextureHandle texture, int width, int height, const unsigned char* rgba);

// Makes a texture trimmed (see OPXTrimmedFrame in sprite.h): what it was made from is only the kept
// parts, and sprites use it by the grid of `sheet`, `width` x `height` pixels in all. Replacing the
// picture makes it an ordinary one again.
bool opx_texture_set_trimmed(OPXSpriteRenderer* r, OPXTextureHandle texture, int width, int height,
                             const OPXSpriteSheet* sheet, const OPXTrimmedFrame* frames, int count);

// Where the pixels of a part of a texture are, in pixels of the texture's own picture. They differ
// from `src` only when it is trimmed; see opx_sheet_trimmed.
void opx_texture_part(const OPXSpriteRenderer* r, OPXTextureHandle texture, OPXRect src, OPXRect* from, OPXRect* kept);

// Reads the file again into a texture that is in use. If it cannot be read the old picture stays.
bool opx_texture_reload(OPXSpriteRenderer* r, OPXTextureHandle texture, const char* path);

void opx_texture_destroy(OPXSpriteRenderer* r, OPXTextureHandle texture);

// False for an invalid handle
bool opx_texture_size(const OPXSpriteRenderer* r, OPXTextureHandle texture, int* width, int* height);
// Where a texture's pixels are in the image the GPU reads: its place in pixels and the size of that
// image (its atlas page, or itself). For code that draws textures in its own way.
bool opx_texture_place(const OPXSpriteRenderer* r, OPXTextureHandle texture, OPXRect* place, int* imageWidth, int* imageHeight);
// How many atlas pages are in use, for engine->stats
int  opx_atlas_pages(const OPXSpriteRenderer* r);

// ── Shaders ───────────────────────────────────────────────────────────────────

// Makes a shader from a compiled fragment shader (.spv). Returns OPX_DEFAULT_SHADER if it cannot
// be used. Most games should use opx_assets_shader() instead, which finds and compiles the file.
OPXShaderHandle opx_shader_load(OPXSpriteRenderer* r, const char* fragSpvPath);

// Reads a shader again. If the new one does not work the old one stays.
bool opx_shader_reload(OPXSpriteRenderer* r, OPXShaderHandle shader, const char* fragSpvPath);

// ── Drawing ───────────────────────────────────────────────────────────────────

// Start of a frame; the engine calls this before your draw callback
void opx_sprites_begin(OPXSpriteRenderer* r, uint32_t frameIndex, float screenWidth, float screenHeight);

// A sprite showing the whole texture at its natural size, centred on (x, y)
OPXSpriteDraw opx_sprite(OPXTextureHandle texture, float x, float y);

// A sprite showing one frame of a sheet, `scale` times its pixel size, centred on (x, y)
OPXSpriteDraw opx_sprite_frame(OPXTextureHandle texture, const OPXSpriteSheet* sheet, int frame,
                               float x, float y, float scale);

// Queues a sprite for this frame. One that cannot be seen (off the screen, or with no texture) is
// dropped at once, so drawing everything and letting the engine leave out the rest is fine.
void opx_sprite_draw(OPXSpriteRenderer* r, const OPXSpriteDraw* sprite);

// Queues an outline of a sprite, `thickness` screen pixels wide, in 0xRRGGBB: what the mouse is on,
// what is chosen. It goes under the sprite, so draw that after it.
void opx_sprite_outline(OPXSpriteRenderer* r, const OPXSpriteDraw* sprite, uint32_t color, float thickness);

// Queues a solid colour rectangle (RGBA 0..255), top-left at (x, y)
void opx_sprites_rect(OPXSpriteRenderer* r, float x, float y, float w, float h,
                      uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca, int layer, float depth);

// Sorts and records everything queued this frame; the engine calls this inside the render pass
// What is queued from here on goes in this part of the window, and its places count from there
void opx_sprites_view(OPXSpriteRenderer* r, OPXRect part);

void opx_sprites_record(OPXSpriteRenderer* r, VkCommandBuffer cmd, VkExtent2D extent);

// ── For screen.c and ui_renderer.c ────────────────────────────────────────────

// One sprite as the GPU gets it: 80 bytes. The vertex shader makes its four corners, so nothing is
// written six times over.
typedef struct {
    float pos[2];      // where its origin is on the screen
    float size[2];
    float origin[2];   // in pixels from its top left corner
    float rotation;
    float flip;        // 1: mirrored left to right, 2: upside down, 3: both; and 4: solid
    float rect[4];     // where the frame lies in the texture: left, top, right, bottom
    float color[4];
    float kept[4];     // the part of rect that has pixels; the rest of a trimmed frame is see-through
} OPXSpriteInstance;
// Draws one that is in `buffer` at this place, now, with a shader
void opx_sprites_record_one(const OPXSpriteRenderer* r, VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize at, uint32_t shader,
                            VkDescriptorSet set, const float screen[2], const float params[4]);

// Makes *set point at a view, allocating it the first time
bool opx_sprites_make_set(OPXSpriteRenderer* r, VkImageView view, VkSampler sampler, VkDescriptorSet* set);
// A texture whose image is someone else's. It lasts as long as the renderer.
OPXTextureHandle opx_texture_adopt(OPXSpriteRenderer* r, VkDescriptorSet set, int width, int height);
// A picture over the whole screen, drawn with a shader
void opx_sprites_record_picture(OPXSpriteRenderer* r, VkCommandBuffer cmd, VkExtent2D extent, VkDescriptorSet set,
                                OPXShaderHandle shader, const float params[4]);

// ── Tiles kept on the GPU (used by tilemap_draw.c) ────────────────────────────

// Whether tiles can be drawn this way
bool opx_tiles_on_gpu(const OPXSpriteRenderer* r);
// The chunk kept for this place of this map if it was made from the same tiles (same hash): its
// number, or -1 if it has to be made
int  opx_tile_chunk_find(OPXSpriteRenderer* r, const void* owner, int cx, int cy, uint64_t hash);
// Keeps a chunk's tiles on the GPU. Its number, or -1 if there was no room (draw it the CPU way).
int  opx_tile_chunk_keep(OPXSpriteRenderer* r, const void* owner, int cx, int cy, uint64_t hash,
                         const OPXTileInstance* tiles, uint32_t count, const OPXTileRun* runs, int runCount);
// Draws a kept chunk this frame, before the sprites of the same layer
void opx_tile_chunk_draw(OPXSpriteRenderer* r, int chunk, const OPXTileLook* look, int layer);

// Order in which two sprites are drawn: negative if `a` goes first. Exposed for tests.
int opx_sprite_compare(const OPXSpriteDraw* a, uint32_t seqA, const OPXSpriteDraw* b, uint32_t seqB);

#endif // OPXIUM_SPRITE_RENDERER_H
