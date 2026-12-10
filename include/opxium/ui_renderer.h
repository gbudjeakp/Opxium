#ifndef OPXIUM_UI_RENDERER_H
#define OPXIUM_UI_RENDERER_H

#include "types.h"

#define OPX_UI_FRAMES_IN_FLIGHT 2
#define OPX_UI_MAX_VERTICES     (6 * 8192)

typedef struct {
    float pos[2];
    float uv[2];
    float color[4];
} OPXUIVertex;

// Batched 2D renderer for rects and text. Coordinates are in logical (window) units.
typedef struct OPXUIRenderer {
    VkDevice device;

    VkImage         atlasImage;
    VkDeviceMemory  atlasMemory;
    VkImageView     atlasView;
    VkSampler       sampler;

    VkDescriptorSetLayout descriptorLayout;
    VkDescriptorPool      descriptorPool;
    VkDescriptorSet       descriptorSet;

    VkPipelineLayout pipelineLayout;
    VkPipeline       pipeline;

    VkBuffer        vertexBuffers[OPX_UI_FRAMES_IN_FLIGHT];
    VkDeviceMemory  vertexMemory[OPX_UI_FRAMES_IN_FLIGHT];
    OPXUIVertex*    mapped[OPX_UI_FRAMES_IN_FLIGHT];

    uint32_t vertexCount;
    uint32_t frame;
    float    screenWidth, screenHeight;
    bool     srgbTarget;

    // Font data (baked at OPX_FONT_BAKE_SIZE pixels)
    void*    bakedChars;
    float    ascentRatio;
    float    atlasSize;
    float    whiteU, whiteV;
} OPXUIRenderer;

OpxiumResult opx_uirender_create(OPXUIRenderer* r, VkDevice device, VkPhysicalDevice physicalDevice,
                                 VkQueue queue, VkCommandPool commandPool, VkRenderPass renderPass,
                                 VkFormat swapchainFormat, const char* vertSpvPath,
                                 const char* fragSpvPath, const char* fontPath);
void opx_uirender_destroy(OPXUIRenderer* r);

// Reset the batch for a new frame; screen size is the logical layout size
void opx_uirender_begin(OPXUIRenderer* r, uint32_t frameIndex, float screenWidth, float screenHeight);

// Colors are sRGB, 0..255 per channel
void opx_uirender_rect(OPXUIRenderer* r, float x, float y, float w, float h,
                       float cr, float cg, float cb, float ca);
void opx_uirender_text(OPXUIRenderer* r, float x, float y, float fontSize, const char* text,
                       int length, float cr, float cg, float cb, float ca);
float opx_uirender_text_width(const OPXUIRenderer* r, const char* text, int length, float fontSize);

// Record draw commands; call inside an active render pass
void opx_uirender_record(OPXUIRenderer* r, VkCommandBuffer cmd, VkExtent2D extent);

#endif // OPXIUM_UI_RENDERER_H
