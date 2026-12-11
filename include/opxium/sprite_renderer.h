#ifndef OPXIUM_SPRITE_RENDERER_H
#define OPXIUM_SPRITE_RENDERER_H

#include "types.h"
#include "math.h"
#include "sprite.h"

#define OPX_MAX_TEXTURES        256
#define OPX_MAX_SPRITES         16384
#define OPX_SPRITE_FRAMES       2   // frames in flight

typedef struct OPXTextureHandle { uint32_t id; } OPXTextureHandle;
#define OPX_INVALID_TEXTURE ((OPXTextureHandle){UINT32_MAX})

// Layers are drawn in this order; within a layer, sprites with a smaller `depth` are drawn first
// (so they end up behind). Sprites that tie keep the order they were submitted in.
enum {
    OPX_LAYER_GROUND  = 0,  // tiles
    OPX_LAYER_OBJECTS = 1,  // characters, items, anything that should sort by depth
    OPX_LAYER_OVERLAY = 2,  // effects drawn over everything in the world
};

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
    int      layer;
    float    depth;
} OPXSpriteDraw;

typedef struct {
    bool     used;
    int      width, height;
    VkImage         image;
    VkDeviceMemory  memory;
    VkImageView     view;
    VkDescriptorSet set;
} OPXTexture;

typedef struct OPXSpriteRenderer {
    VkDevice         device;
    VkPhysicalDevice physicalDevice;
    VkQueue          queue;
    VkCommandPool    commandPool;

    VkSampler             sampler;
    VkDescriptorSetLayout descriptorLayout;
    VkDescriptorPool      descriptorPool;
    VkPipelineLayout      pipelineLayout;
    VkPipeline            pipeline;

    VkBuffer       vertexBuffers[OPX_SPRITE_FRAMES];
    VkDeviceMemory vertexMemory[OPX_SPRITE_FRAMES];
    void*          mapped[OPX_SPRITE_FRAMES];

    OPXTexture       textures[OPX_MAX_TEXTURES];
    OPXTextureHandle whiteTexture;  // 1x1 white, used by opx_sprites_rect

    OPXSpriteDraw* drawQueue;       // sprites submitted this frame
    uint32_t       count;
    uint32_t       frame;
    float          screenWidth, screenHeight;
    bool           srgbTarget;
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

// Creates a texture from width * height RGBA pixels (4 bytes each)
OPXTextureHandle opx_texture_create(OPXSpriteRenderer* r, int width, int height, const unsigned char* rgba);

void opx_texture_destroy(OPXSpriteRenderer* r, OPXTextureHandle texture);

// False for an invalid handle
bool opx_texture_size(const OPXSpriteRenderer* r, OPXTextureHandle texture, int* width, int* height);

// ── Drawing ───────────────────────────────────────────────────────────────────

// Start of a frame; the engine calls this before your draw callback
void opx_sprites_begin(OPXSpriteRenderer* r, uint32_t frameIndex, float screenWidth, float screenHeight);

// A sprite showing the whole texture at its natural size, centred on (x, y)
OPXSpriteDraw opx_sprite(OPXTextureHandle texture, float x, float y);

// A sprite showing one frame of a sheet, `scale` times its pixel size, centred on (x, y)
OPXSpriteDraw opx_sprite_frame(OPXTextureHandle texture, const OPXSpriteSheet* sheet, int frame,
                               float x, float y, float scale);

// Queues a sprite for this frame. Silently ignored if the queue is full.
void opx_sprite_draw(OPXSpriteRenderer* r, const OPXSpriteDraw* sprite);

// Queues a solid colour rectangle (RGBA 0..255), top-left at (x, y)
void opx_sprites_rect(OPXSpriteRenderer* r, float x, float y, float w, float h,
                      uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca, int layer, float depth);

// Sorts and records everything queued this frame; the engine calls this inside the render pass
void opx_sprites_record(OPXSpriteRenderer* r, VkCommandBuffer cmd, VkExtent2D extent);

// Order in which two sprites are drawn: negative if `a` goes first. Exposed for tests.
int opx_sprite_compare(const OPXSpriteDraw* a, uint32_t seqA, const OPXSpriteDraw* b, uint32_t seqB);

#endif // OPXIUM_SPRITE_RENDERER_H
