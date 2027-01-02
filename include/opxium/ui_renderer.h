#ifndef OPXIUM_UI_RENDERER_H
#define OPXIUM_UI_RENDERER_H

#include "types.h"
#include "math.h"
#include "sprite_renderer.h"
#include "ui_font.h"

#define OPX_UI_FRAMES_IN_FLIGHT 2
#define OPX_UI_MAX_VERTICES     (6 * 8192)
#define OPX_UI_MAX_BATCHES      1024
#define OPX_UI_MAX_CLIPS        16

typedef struct {
    float pos[2];
    float uv[2];
    float color[4];
    float box[4];       // where this corner is from the middle of the shape, and half the shape's size
    float radii[4];     // of the corners: top left, top right, bottom right, bottom left
    float extra[4];     // border: widths left, right, top, bottom. Picture: a colour laid over it
    float kind;
} OPXUIVertex;

// A picture for the UI: a texture or a part of one
typedef struct {
    OPXTextureHandle texture;
    OPXRect  src;       // in pixels; all zero = the whole texture
    float    slice;     // pixels from each edge that keep their shape when the picture is stretched, for
                        // frames and buttons; the middle stretches. 0 stretches everything
    float    scale;     // how big one pixel of the edges is on screen; 0 = 1
    bool     flipX;
    uint8_t  tint[4];   // RGBA 0..255; all zero = as it is
    OPXShaderHandle shader;     // from opx_assets_shader, the same shaders as for sprites; {0} = none. Such a
                                // picture has no slice and no round corners
    float    params[4];         // opx_params in the shader
} OPXUIPicture;

typedef struct {
    uint32_t texture;           // UINT32_MAX = the letters
    OPXRect  clip;
    uint32_t first, count;
    uint32_t shader;            // 0, or the shader of the one sprite this is
    float    params[4];
} OPXUIBatch;

// Batched 2D renderer for rectangles, pictures and text. Coordinates are in logical (window) units.
typedef struct OPXUIRenderer {
    VkDevice device;

    VkImage         atlasImage;
    VkDeviceMemory  atlasMemory;
    VkImageView     atlasView;
    VkSampler       sampler;
    bool            atlasReady;     // has been uploaded at least once

    VkDescriptorSetLayout descriptorLayout;
    VkDescriptorPool      descriptorPool;
    VkDescriptorSet       descriptorSet;

    VkPipelineLayout pipelineLayout;
    VkPipeline       pipeline;

    VkBuffer        vertexBuffers[OPX_UI_FRAMES_IN_FLIGHT];
    VkDeviceMemory  vertexMemory[OPX_UI_FRAMES_IN_FLIGHT];
    OPXUIVertex*    mapped[OPX_UI_FRAMES_IN_FLIGHT];
    VkBuffer        uploadBuffers[OPX_UI_FRAMES_IN_FLIGHT];
    VkDeviceMemory  uploadMemory[OPX_UI_FRAMES_IN_FLIGHT];
    void*           uploadMapped[OPX_UI_FRAMES_IN_FLIGHT];

    const OPXSpriteRenderer* sprites;   // who owns the textures; NULL = no pictures
    OPXFonts   fonts;

    OPXUIBatch batches[OPX_UI_MAX_BATCHES];
    uint32_t   batchCount;
    OPXRect    clips[OPX_UI_MAX_CLIPS];
    int        clipCount;

    uint32_t vertexCount;
    uint32_t frame;
    float    screenWidth, screenHeight;
    float    pixelScale;        // pixels per logical unit: 2 on a Retina display
    bool     srgbTarget;
} OPXUIRenderer;

OpxiumResult opx_uirender_create(OPXUIRenderer* r, VkDevice device, VkPhysicalDevice physicalDevice,
                                 VkRenderPass renderPass, VkFormat swapchainFormat, const char* vertSpvPath,
                                 const char* fragSpvPath, const char* fontPath, const OPXSpriteRenderer* sprites);
void opx_uirender_destroy(OPXUIRenderer* r);

// Reset the batch for a new frame; screen size is the logical layout size
void opx_uirender_begin(OPXUIRenderer* r, uint32_t frameIndex, float screenWidth, float screenHeight, float pixelScale);

// Colors are sRGB, 0..255 per channel
void opx_uirender_rect(OPXUIRenderer* r, float x, float y, float w, float h, float cr, float cg, float cb, float ca);
void opx_uirender_text(OPXUIRenderer* r, float x, float y, float fontSize, const char* text, int length,
                       float cr, float cg, float cb, float ca);
float opx_uirender_text_width(const OPXUIRenderer* r, const char* text, int length, float fontSize);

// With everything: `radii` are of the corners (top left, top right, bottom right, bottom left), NULL
// for square ones. `font` is from opx_fonts_add or opx_assets_font.
void opx_uirender_box(OPXUIRenderer* r, OPXRect box, const float radii[4], const float color[4]);
void opx_uirender_text_font(OPXUIRenderer* r, int font, float x, float y, float fontSize, float spacing,
                            const char* text, int length, const float color[4]);

// `widths`: left, right, top, bottom, inside the box
void opx_uirender_border(OPXUIRenderer* r, OPXRect box, const float radii[4], const float widths[4], const float color[4]);

// `over` is a colour laid over the picture, its alpha saying how strongly; NULL = none
void opx_uirender_picture(OPXUIRenderer* r, const OPXUIPicture* picture, OPXRect box, const float radii[4],
                          const float over[4]);

// Nothing outside the box is drawn until the matching pop. Boxes inside boxes: only what is in all.
void opx_uirender_clip_push(OPXUIRenderer* r, OPXRect box);
void opx_uirender_clip_pop(OPXUIRenderer* r);

// Sends new letters to the GPU; call before the render pass begins
void opx_uirender_upload(OPXUIRenderer* r, VkCommandBuffer cmd);

// Record draw commands; call inside an active render pass
void opx_uirender_record(OPXUIRenderer* r, VkCommandBuffer cmd, VkExtent2D extent);

#endif // OPXIUM_UI_RENDERER_H
