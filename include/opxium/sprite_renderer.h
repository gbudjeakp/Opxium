#ifndef OPXIUM_SPRITE_RENDERER_H
#define OPXIUM_SPRITE_RENDERER_H

#include "types.h"
#include "math.h"
#include "sprite.h"

#define OPX_MAX_TEXTURES        256
#define OPX_MAX_SPRITES         16384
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
    int      layer;
    float    depth;
    OPXShaderHandle shader;     // see opx_assets_shader in assets.h; {0} = the plain one
    float    params[4];         // four numbers for the shader, opx_params in the GLSL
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
    VkPipeline            pipelines[OPX_MAX_SHADERS];   // by shader handle; 0 is the plain one
    VkPipeline            glowPipelines[OPX_MAX_SHADERS];   // the same shaders, for sprites that glow
    VkRenderPass          renderPass;
    char                  vertPath[1024];

    VkBuffer       vertexBuffers[OPX_SPRITE_FRAMES];
    VkDeviceMemory vertexMemory[OPX_SPRITE_FRAMES];
    void*          mapped[OPX_SPRITE_FRAMES];

    OPXTexture       textures[OPX_MAX_TEXTURES];
    OPXTextureHandle whiteTexture;  // 1x1 white, used by opx_sprites_rect

    OPXSpriteDraw* drawQueue;       // sprites submitted this frame
    uint32_t       count;
    uint32_t       frame;
    float          time;            // seconds since the start, for shaders and animated tiles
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

// Puts a new picture, of any size, in a texture that is already in use. The handle stays the same.
bool opx_texture_replace(OPXSpriteRenderer* r, OPXTextureHandle texture, int width, int height, const unsigned char* rgba);

// Reads the file again into a texture that is in use. If it cannot be read the old picture stays.
bool opx_texture_reload(OPXSpriteRenderer* r, OPXTextureHandle texture, const char* path);

void opx_texture_destroy(OPXSpriteRenderer* r, OPXTextureHandle texture);

// False for an invalid handle
bool opx_texture_size(const OPXSpriteRenderer* r, OPXTextureHandle texture, int* width, int* height);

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
