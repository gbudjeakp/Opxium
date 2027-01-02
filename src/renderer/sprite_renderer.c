#include "opxium/sprite_renderer.h"
#include <stb_image.h>
#include "vk_util.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


typedef OPXSpriteInstance SpriteInstance;

// What every shader is given besides the vertices. shaders/include/opxium.glsl has the same list.
typedef struct {
    float screen[2];
    float time;
    float srgb;
    float params[4];
} SpritePush;

// The tile vertex shader's block: the sprite one, then how to place tiles (see shaders/tile.vert)
typedef struct {
    SpritePush base;
    float camera[2], middle[2];
    float zoom, tileSize, heightScale, frameCount;
    float cell[2], stride[2], start[2], image[2];
    float columns;
    float pad[3];
} TilePush;

struct OPXTileDrawItem {
    int         chunk;
    int         layer;
    OPXTileLook look;
};

#define PUSH_STAGES (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)

static float srgb_to_linear(float c255) {
    float c = c255 / 255.0f;
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static VkFormat texture_format(const OPXSpriteRenderer* r) {
    return r->srgbTarget ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
}

// strdup is not in C11
static char* copy_string(const char* text) {
    size_t n = strlen(text) + 1;
    char* copy = malloc(n);
    if (copy) memcpy(copy, text, n);
    return copy;
}

// ── Pipeline ──────────────────────────────────────────────────────────────────

// What all the shaders share: how a texture and the push constants reach them
static bool create_layout(OPXSpriteRenderer* r) {
    VkSamplerCreateInfo samplerInfo = {0};
    samplerInfo.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter    = VK_FILTER_NEAREST; // crisp pixel art
    samplerInfo.minFilter    = VK_FILTER_NEAREST;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(r->device, &samplerInfo, NULL, &r->sampler) != VK_SUCCESS) return false;

    VkDescriptorSetLayoutBinding binding = {0};
    binding.binding         = 0;
    binding.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding.descriptorCount = 1;
    binding.stageFlags      = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo layoutInfo = {0};
    layoutInfo.sType        = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 1;
    layoutInfo.pBindings    = &binding;
    if (vkCreateDescriptorSetLayout(r->device, &layoutInfo, NULL, &r->descriptorLayout) != VK_SUCCESS)
        return false;

    // A set for every texture, one spare to replace with, three for screen.c, and one for each atlas page
    VkDescriptorPoolSize poolSize = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, OPX_MAX_TEXTURES + 4 + OPX_ATLAS_MAX_PAGES};
    VkDescriptorPoolCreateInfo poolInfo = {0};
    poolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags         = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets       = OPX_MAX_TEXTURES + 4 + OPX_ATLAS_MAX_PAGES;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes    = &poolSize;
    if (vkCreateDescriptorPool(r->device, &poolInfo, NULL, &r->descriptorPool) != VK_SUCCESS)
        return false;

    VkPushConstantRange push = {PUSH_STAGES, 0, sizeof(TilePush)};   // sprites use the first part
    VkPipelineLayoutCreateInfo plInfo = {0};
    plInfo.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plInfo.setLayoutCount         = 1;
    plInfo.pSetLayouts            = &r->descriptorLayout;
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges    = &push;
    return vkCreatePipelineLayout(r->device, &plInfo, NULL, &r->pipelineLayout) == VK_SUCCESS;
}

static bool create_pipeline_from(OPXSpriteRenderer* r, const char* vertPath, const char* fragPath, OPXBlend mode, bool tiles,
                                 VkPipeline* pipeline) {
    VkShaderModule vert = opx_vk_load_shader(r->device, vertPath);
    VkShaderModule frag = opx_vk_load_shader(r->device, fragPath);
    if (!vert || !frag) {
        if (vert) vkDestroyShaderModule(r->device, vert, NULL);
        if (frag) vkDestroyShaderModule(r->device, frag, NULL);
        return false;
    }

    VkPipelineShaderStageCreateInfo stages[2] = {0};
    stages[0].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage  = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName  = "main";
    stages[1].sType  = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage  = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName  = "main";
    // opx_blend in opxium.glsl; a shader that does not have it does not mind
    const int32_t blendConstant = (int32_t)mode;
    const VkSpecializationMapEntry constantEntry = {0, 0, sizeof(blendConstant)};
    const VkSpecializationInfo constants = {1, &constantEntry, sizeof(blendConstant), &blendConstant};
    stages[1].pSpecializationInfo = &constants;

    VkVertexInputBindingDescription bindingDesc = {0, sizeof(SpriteInstance), VK_VERTEX_INPUT_RATE_INSTANCE};
    VkVertexInputAttributeDescription attrs[5] = {
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SpriteInstance, pos)},        // pos, size
        {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SpriteInstance, origin)},     // origin, rotation, flip
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SpriteInstance, rect)},
        {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SpriteInstance, color)},
        {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SpriteInstance, kept)},
    };
    if (tiles) {
        bindingDesc.stride = sizeof(OPXTileInstance);
        attrs[0] = (VkVertexInputAttributeDescription){0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(OPXTileInstance, x)};
        attrs[1] = (VkVertexInputAttributeDescription){1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(OPXTileInstance, frames)};
    }
    VkPipelineVertexInputStateCreateInfo vertexInput = {0};
    vertexInput.sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount   = 1;
    vertexInput.pVertexBindingDescriptions      = &bindingDesc;
    vertexInput.vertexAttributeDescriptionCount = tiles ? 2 : 5;
    vertexInput.pVertexAttributeDescriptions    = attrs;

    VkPipelineInputAssemblyStateCreateInfo assembly = {0};
    assembly.sType    = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo viewport = {0};
    viewport.sType         = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewport.viewportCount = 1;
    viewport.scissorCount  = 1;

    VkPipelineRasterizationStateCreateInfo raster = {0};
    raster.sType       = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.cullMode    = VK_CULL_MODE_NONE;
    raster.frontFace   = VK_FRONT_FACE_CLOCKWISE;
    raster.lineWidth   = 1.0f;

    VkPipelineMultisampleStateCreateInfo msaa = {0};
    msaa.sType                = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    msaa.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blendAttachment = {0};
    blendAttachment.blendEnable         = VK_TRUE;
    blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blendAttachment.dstColorBlendFactor = mode == OPX_BLEND_ADD ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.colorBlendOp        = VK_BLEND_OP_ADD;
    blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.alphaBlendOp        = VK_BLEND_OP_ADD;
    // For these opx_blended has multiplied the colour by its alpha already
    if (mode == OPX_BLEND_MULTIPLY) {
        blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR;
    } else if (mode == OPX_BLEND_SCREEN) {
        blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    } else if (mode == OPX_BLEND_SUBTRACT) {
        blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.colorBlendOp        = VK_BLEND_OP_REVERSE_SUBTRACT;
    }
    blendAttachment.colorWriteMask      = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                                          VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;

    VkPipelineColorBlendStateCreateInfo blend = {0};
    blend.sType           = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments    = &blendAttachment;

    VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic = {0};
    dynamic.sType             = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates    = dynamicStates;

    VkGraphicsPipelineCreateInfo pipelineInfo = {0};
    pipelineInfo.sType               = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount          = 2;
    pipelineInfo.pStages             = stages;
    pipelineInfo.pVertexInputState   = &vertexInput;
    pipelineInfo.pInputAssemblyState = &assembly;
    pipelineInfo.pViewportState      = &viewport;
    pipelineInfo.pRasterizationState = &raster;
    pipelineInfo.pMultisampleState   = &msaa;
    pipelineInfo.pColorBlendState    = &blend;
    pipelineInfo.pDynamicState       = &dynamic;
    pipelineInfo.layout              = r->pipelineLayout;
    pipelineInfo.renderPass          = r->renderPass;

    VkResult res = vkCreateGraphicsPipelines(r->device, VK_NULL_HANDLE, 1, &pipelineInfo, NULL, pipeline);
    vkDestroyShaderModule(r->device, vert, NULL);
    vkDestroyShaderModule(r->device, frag, NULL);
    return res == VK_SUCCESS;
}

static bool create_pipeline(OPXSpriteRenderer* r, const char* fragPath, OPXBlend mode, VkPipeline* pipeline) {
    return create_pipeline_from(r, r->vertPath, fragPath, mode, false, pipeline);
}

// The shader twice: for sprites that cover what is behind them and for sprites that glow
static bool create_pipelines(OPXSpriteRenderer* r, const char* fragPath, VkPipeline* plain, VkPipeline* glow) {
    *plain = *glow = VK_NULL_HANDLE;
    if (create_pipeline(r, fragPath, OPX_BLEND_ALPHA, plain) && create_pipeline(r, fragPath, OPX_BLEND_ADD, glow)) return true;
    if (*plain) vkDestroyPipeline(r->device, *plain, NULL);
    *plain = *glow = VK_NULL_HANDLE;
    return false;
}

static void drop_blends(OPXSpriteRenderer* r, uint32_t shader) {
    for (int m = 0; m < OPX_BLEND_COUNT; m++) {
        if (r->blendPipelines[shader][m]) vkDestroyPipeline(r->device, r->blendPipelines[shader][m], NULL);
        r->blendPipelines[shader][m] = VK_NULL_HANDLE;
    }
}

// The pipeline a sprite is drawn with. Most games never use the rarer ways, so those are made when asked for.
static VkPipeline sprite_pipeline(OPXSpriteRenderer* r, uint32_t shader, const OPXSpriteDraw* s) {
    if (s->glow || s->blend == OPX_BLEND_ADD) return r->glowPipelines[shader];
    if (s->blend <= OPX_BLEND_ALPHA || s->blend >= OPX_BLEND_COUNT) return r->pipelines[shader];
    VkPipeline* p = &r->blendPipelines[shader][s->blend];
    if (!*p && (!r->shaderPaths[shader] || !create_pipeline(r, r->shaderPaths[shader], s->blend, p))) {
        *p = VK_NULL_HANDLE;
        return r->pipelines[shader];
    }
    return *p;
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

// The vertex buffer of one frame in flight, with room for `sprites` sprites. Only called for a
// frame the GPU has finished with, so the old buffer can go at once.
static bool make_vertex_buffer(OPXSpriteRenderer* r, int frame, uint32_t sprites) {
    if (r->mapped[frame]) vkUnmapMemory(r->device, r->vertexMemory[frame]);
    if (r->vertexBuffers[frame]) vkDestroyBuffer(r->device, r->vertexBuffers[frame], NULL);
    if (r->vertexMemory[frame]) vkFreeMemory(r->device, r->vertexMemory[frame], NULL);
    r->mapped[frame] = NULL;
    r->vertexBuffers[frame] = VK_NULL_HANDLE;
    r->vertexMemory[frame] = VK_NULL_HANDLE;
    r->vertexCapacity[frame] = 0;

    const VkDeviceSize size = sizeof(SpriteInstance) * ((VkDeviceSize)sprites + 1);   // and one for the whole screen
    if (!opx_vk_create_buffer(r->device, r->physicalDevice, size, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                              &r->vertexBuffers[frame], &r->vertexMemory[frame]) ||
        vkMapMemory(r->device, r->vertexMemory[frame], 0, size, 0, &r->mapped[frame]) != VK_SUCCESS) {
        r->mapped[frame] = NULL;
        return false;
    }
    r->vertexCapacity[frame] = sprites;
    return true;
}

OpxiumResult opx_sprites_create(OPXSpriteRenderer* r, VkDevice device, VkPhysicalDevice physicalDevice,
                                VkQueue queue, VkCommandPool commandPool, VkRenderPass renderPass,
                                VkFormat swapchainFormat, const char* vertSpvPath,
                                const char* fragSpvPath) {
    memset(r, 0, sizeof(*r));
    r->device         = device;
    r->physicalDevice = physicalDevice;
    r->queue          = queue;
    r->commandPool    = commandPool;
    r->whiteTexture   = OPX_INVALID_TEXTURE;
    r->srgbTarget     = swapchainFormat == VK_FORMAT_B8G8R8A8_SRGB ||
                        swapchainFormat == VK_FORMAT_R8G8B8A8_SRGB;

    const char* atlas = getenv("OPXIUM_ATLAS");   // 0: every texture on its own, to compare
    r->atlasOff       = atlas && strcmp(atlas, "0") == 0;
    r->renderPass     = renderPass;
    snprintf(r->vertPath, sizeof(r->vertPath), "%s", vertSpvPath);
    // shaders/tile.vert is built next to sprite.vert
    snprintf(r->tileVertPath, sizeof(r->tileVertPath), "%s", vertSpvPath);
    char* name = strstr(r->tileVertPath, "sprite.vert.spv");
    if (name) memcpy(name, "tile.vert.spv\0", 14);
    FILE* tileShader = name ? fopen(r->tileVertPath, "rb") : NULL;
    if (tileShader) fclose(tileShader);
    const char* gpuTiles = getenv("OPXIUM_GPU_TILES");   // 0: every tile is a sprite, to compare
    r->tilesOff = !tileShader || (gpuTiles && strcmp(gpuTiles, "0") == 0);

    r->drawQueue = malloc(sizeof(OPXSpriteDraw) * OPX_MAX_SPRITES);
    r->capacity  = OPX_MAX_SPRITES;
    for (int i = 0; i < 256; i++) r->srgbTable[i] = srgb_to_linear((float)i);
    r->shaderPaths[0] = copy_string(fragSpvPath);
    if (!r->drawQueue || !create_layout(r) || !create_pipelines(r, fragSpvPath, &r->pipelines[0], &r->glowPipelines[0])) {
        opx_sprites_destroy(r);
        return OPXIUM_ERROR_VULKAN_FAILED;
    }

    for (int i = 0; i < OPX_SPRITE_FRAMES; i++) {
        if (!make_vertex_buffer(r, i, OPX_MAX_SPRITES)) {
            opx_sprites_destroy(r);
            return OPXIUM_ERROR_VULKAN_FAILED;
        }
    }

    const unsigned char white[4] = {255, 255, 255, 255};
    r->whiteTexture = opx_texture_create(r, 1, 1, white);
    if (r->whiteTexture.id == OPX_INVALID_TEXTURE.id) {
        opx_sprites_destroy(r);
        return OPXIUM_ERROR_VULKAN_FAILED;
    }

    printf("[Opxium Sprites] Renderer created\n");
    return OPXIUM_SUCCESS;
}

void opx_sprites_destroy(OPXSpriteRenderer* r) {
    if (!r->device) return;
    vkDeviceWaitIdle(r->device);

    for (uint32_t i = 0; i < OPX_MAX_TEXTURES; i++) {
        OPXTexture* t = &r->textures[i];
        if (!t->used) continue;
        free(t->trimmed);
        if (t->view) vkDestroyImageView(r->device, t->view, NULL);
        if (t->image) vkDestroyImage(r->device, t->image, NULL);
        if (t->memory) vkFreeMemory(r->device, t->memory, NULL);
    }
    for (int i = 0; i < OPX_TILE_CHUNKS_KEPT; i++) {
        OPXTileChunk* c = &r->chunks[i];
        if (c->buffer) vkDestroyBuffer(r->device, c->buffer, NULL);
        if (c->memory) vkFreeMemory(r->device, c->memory, NULL);
        free(c->runs);
    }
    for (uint32_t i = 0; i < r->graveCount; i++) {
        vkDestroyBuffer(r->device, r->graveyard[i].buffer, NULL);
        vkFreeMemory(r->device, r->graveyard[i].memory, NULL);
    }
    free(r->graveyard);
    free(r->tileQueue);
    for (int i = 0; i < OPX_MAX_SHADERS; i++) {
        if (r->tilePipelines[i]) vkDestroyPipeline(r->device, r->tilePipelines[i], NULL);
        free(r->shaderPaths[i]);
    }
    for (int i = 0; i < OPX_ATLAS_MAX_PAGES; i++) {   // their sets go with the pool
        OPXAtlasPage* p = &r->pages[i];
        if (p->view) vkDestroyImageView(r->device, p->view, NULL);
        if (p->image) vkDestroyImage(r->device, p->image, NULL);
        if (p->memory) vkFreeMemory(r->device, p->memory, NULL);
    }
    for (int i = 0; i < OPX_SPRITE_FRAMES; i++) {
        if (r->mapped[i]) vkUnmapMemory(r->device, r->vertexMemory[i]);
        if (r->vertexBuffers[i]) vkDestroyBuffer(r->device, r->vertexBuffers[i], NULL);
        if (r->vertexMemory[i]) vkFreeMemory(r->device, r->vertexMemory[i], NULL);
    }
    for (int i = 0; i < OPX_MAX_SHADERS; i++) {
        if (r->pipelines[i]) vkDestroyPipeline(r->device, r->pipelines[i], NULL);
        if (r->glowPipelines[i]) vkDestroyPipeline(r->device, r->glowPipelines[i], NULL);
        drop_blends(r, i);
    }
    if (r->pipelineLayout) vkDestroyPipelineLayout(r->device, r->pipelineLayout, NULL);
    if (r->descriptorPool) vkDestroyDescriptorPool(r->device, r->descriptorPool, NULL);
    if (r->descriptorLayout) vkDestroyDescriptorSetLayout(r->device, r->descriptorLayout, NULL);
    if (r->sampler) vkDestroySampler(r->device, r->sampler, NULL);
    free(r->drawQueue);
    free(r->sortScratch);
    memset(r, 0, sizeof(*r));
}

// ── Textures ──────────────────────────────────────────────────────────────────

bool opx_sprites_make_set(OPXSpriteRenderer* r, VkImageView view, VkSampler sampler, VkDescriptorSet* set) {
    VkDescriptorSetAllocateInfo setInfo = {0};
    setInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool     = r->descriptorPool;
    setInfo.descriptorSetCount = 1;
    setInfo.pSetLayouts        = &r->descriptorLayout;
    if (!*set && vkAllocateDescriptorSets(r->device, &setInfo, set) != VK_SUCCESS) { *set = VK_NULL_HANDLE; return false; }
    VkDescriptorImageInfo imageInfo = {sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write = {0};
    write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet          = *set;
    write.descriptorCount = 1;
    write.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo      = &imageInfo;
    vkUpdateDescriptorSets(r->device, 1, &write, 0, NULL);
    return true;
}

static bool make_set(OPXSpriteRenderer* r, VkImageView view, VkDescriptorSet* set) {
    *set = VK_NULL_HANDLE;
    return opx_sprites_make_set(r, view, r->sampler, set);
}

OPXTextureHandle opx_texture_adopt(OPXSpriteRenderer* r, VkDescriptorSet set, int width, int height) {
    for (uint32_t i = 0; i < OPX_MAX_TEXTURES; i++) {
        if (r->textures[i].used) continue;
        r->textures[i] = (OPXTexture){.used = true, .width = width, .height = height, .set = set};
        return (OPXTextureHandle){i};
    }
    return OPX_INVALID_TEXTURE;
}

// A texture with an image of its own
static bool upload_alone(OPXSpriteRenderer* r, OPXTexture* t, int width, int height, const unsigned char* rgba) {
    memset(t, 0, sizeof(*t));
    if (!opx_vk_create_image_rgba(r->device, r->physicalDevice, r->queue, r->commandPool, width, height,
                                  texture_format(r), rgba, &t->image, &t->memory, &t->view))
        return false;
    if (!make_set(r, t->view, &t->set)) {
        vkDestroyImageView(r->device, t->view, NULL);
        vkDestroyImage(r->device, t->image, NULL);
        vkFreeMemory(r->device, t->memory, NULL);
        memset(t, 0, sizeof(*t));
        return false;
    }
    t->used   = true;
    t->width  = width;
    t->height = height;
    return true;
}

// ── Atlas pages ───────────────────────────────────────────────────────────────

static bool open_page(OPXSpriteRenderer* r, OPXAtlasPage* p) {
    int size = p == &r->pages[0] ? OPX_ATLAS_FIRST : OPX_ATLAS_SIZE;
    unsigned char* clear = calloc((size_t)size * size, 4);
    if (!clear) return false;
    memset(p, 0, sizeof(*p));
    bool ok = opx_vk_create_image_rgba(r->device, r->physicalDevice, r->queue, r->commandPool, size,
                                       size, texture_format(r), clear, &p->image, &p->memory, &p->view);
    free(clear);
    if (ok && make_set(r, p->view, &p->set)) {
        p->used = true;
        p->size = size;
        return true;
    }
    if (p->view) vkDestroyImageView(r->device, p->view, NULL);
    if (p->image) vkDestroyImage(r->device, p->image, NULL);
    if (p->memory) vkFreeMemory(r->device, p->memory, NULL);
    memset(p, 0, sizeof(*p));
    return false;
}

// Room for w x h in a page: along a shelf of about the same height, or on a new shelf
static bool find_room(OPXAtlasPage* p, int w, int h, int* x, int* y) {
    int best = -1;
    for (int i = 0; i < p->shelfCount; i++) {
        int sh = p->shelves[i].height;
        if (h <= sh && h * 4 >= sh * 3 && p->shelves[i].x + w <= p->size &&
            (best < 0 || sh < p->shelves[best].height))
            best = i;
    }
    if (best < 0 && p->top + h <= p->size && p->shelfCount < OPX_ATLAS_SHELVES) {
        best = p->shelfCount++;
        p->shelves[best].y = p->top;
        p->shelves[best].height = h;
        p->shelves[best].x = 0;
        p->top += h;
    }
    if (best < 0) return false;
    *x = p->shelves[best].x;
    *y = p->shelves[best].y;
    p->shelves[best].x += w;
    return true;
}

// The picture with a border of one pixel copied from its edge, so a sprite drawn between pixels
// never picks up its neighbour in the page
static unsigned char* with_border(int width, int height, const unsigned char* rgba) {
    int w = width + 2, h = height + 2;
    unsigned char* out = malloc((size_t)w * h * 4);
    if (!out) return NULL;
    for (int y = 0; y < h; y++) {
        int sy = y - 1 < 0 ? 0 : y - 1 >= height ? height - 1 : y - 1;
        for (int x = 0; x < w; x++) {
            int sx = x - 1 < 0 ? 0 : x - 1 >= width ? width - 1 : x - 1;
            memcpy(out + ((size_t)y * w + x) * 4, rgba + ((size_t)sy * width + sx) * 4, 4);
        }
    }
    return out;
}

static bool write_into_page(OPXSpriteRenderer* r, const OPXAtlasPage* p, int x, int y, int width, int height,
                            const unsigned char* rgba) {
    unsigned char* bordered = with_border(width, height, rgba);
    if (!bordered) return false;
    bool ok = opx_vk_write_image_region(r->device, r->physicalDevice, r->queue, r->commandPool, p->image,
                                        x - 1, y - 1, width + 2, height + 2, bordered);
    free(bordered);
    return ok;
}

static bool upload_to_atlas(OPXSpriteRenderer* r, OPXTexture* t, int width, int height, const unsigned char* rgba) {
    if (r->atlasOff || width > OPX_ATLAS_LARGEST || height > OPX_ATLAS_LARGEST) return false;
    for (int i = 0; i < OPX_ATLAS_MAX_PAGES; i++) {
        OPXAtlasPage* p = &r->pages[i];
        if (!p->used && !open_page(r, p)) return false;
        int x, y;
        if (!find_room(p, width + 2, height + 2, &x, &y)) continue;
        if (!write_into_page(r, p, x + 1, y + 1, width, height, rgba)) return false;
        memset(t, 0, sizeof(*t));
        t->used   = true;
        t->width  = width;
        t->height = height;
        t->set    = p->set;
        t->page   = i + 1;
        t->atlasX = x + 1;
        t->atlasY = y + 1;
        p->live++;
        return true;
    }
    return false;   // every page is full: it gets its own image
}

static bool upload_texture(OPXSpriteRenderer* r, OPXTexture* t, int width, int height, const unsigned char* rgba) {
    return upload_to_atlas(r, t, width, height, rgba) || upload_alone(r, t, width, height, rgba);
}

OPXTextureHandle opx_texture_create(OPXSpriteRenderer* r, int width, int height, const unsigned char* rgba) {
    if (width <= 0 || height <= 0 || !rgba) return OPX_INVALID_TEXTURE;

    uint32_t slot = OPX_MAX_TEXTURES;
    for (uint32_t i = 0; i < OPX_MAX_TEXTURES; i++) {
        if (!r->textures[i].used) { slot = i; break; }
    }
    if (slot == OPX_MAX_TEXTURES) {
        fprintf(stderr, "[Opxium Sprites] No room for %s: there are %d textures already\n", r->loading ? r->loading : "a picture",
                OPX_MAX_TEXTURES);
        return OPX_INVALID_TEXTURE;
    }
    return upload_texture(r, &r->textures[slot], width, height, rgba) ? (OPXTextureHandle){slot} : OPX_INVALID_TEXTURE;
}

static void forget_trimmed(OPXTexture* t) {
    free(t->trimmed);
    t->trimmed = NULL;
    t->trimmedCount = 0;
}

static void release_texture(OPXSpriteRenderer* r, OPXTexture* t) {
    forget_trimmed(t);
    if (t->page > 0) {   // its corner of the page is left; an empty page starts again
        OPXAtlasPage* p = &r->pages[t->page - 1];
        if (--p->live <= 0) {
            p->live = 0;
            p->shelfCount = 0;
            p->top = 0;
        }
        memset(t, 0, sizeof(*t));
        return;
    }
    vkDeviceWaitIdle(r->device); // a frame in flight may still be sampling it
    vkFreeDescriptorSets(r->device, r->descriptorPool, 1, &t->set);
    vkDestroyImageView(r->device, t->view, NULL);
    vkDestroyImage(r->device, t->image, NULL);
    vkFreeMemory(r->device, t->memory, NULL);
    memset(t, 0, sizeof(*t));
}

bool opx_texture_replace(OPXSpriteRenderer* r, OPXTextureHandle texture, int width, int height, const unsigned char* rgba) {
    if (texture.id >= OPX_MAX_TEXTURES || !r->textures[texture.id].used || width <= 0 || height <= 0 || !rgba) return false;
    OPXTexture* t = &r->textures[texture.id];
    if (t->page > 0 && t->width == width && t->height == height) {   // the same size: drawn over in place
        vkDeviceWaitIdle(r->device);
        forget_trimmed(t);
        return write_into_page(r, &r->pages[t->page - 1], t->atlasX, t->atlasY, width, height, rgba);
    }
    OPXTexture fresh;
    if (!upload_texture(r, &fresh, width, height, rgba)) return false;   // the old picture stays
    release_texture(r, t);
    *t = fresh;
    return true;
}

bool opx_texture_set_trimmed(OPXSpriteRenderer* r, OPXTextureHandle texture, int width, int height,
                             const OPXSpriteSheet* sheet, const OPXTrimmedFrame* frames, int count) {
    if (texture.id >= OPX_MAX_TEXTURES || !r->textures[texture.id].used || count <= 0) return false;
    OPXTexture* t = &r->textures[texture.id];
    OPXTrimmedFrame* copy = malloc(sizeof(*copy) * (size_t)count);
    if (!copy) return false;
    memcpy(copy, frames, sizeof(*copy) * (size_t)count);
    forget_trimmed(t);
    t->trimmed      = copy;
    t->trimmedCount = count;
    t->sheet        = *sheet;
    t->gridW        = width;
    t->gridH        = height;
    return true;
}

// Its size as sprites see it
static int seen_width(const OPXTexture* t)  { return t->trimmed ? t->gridW : t->width; }
static int seen_height(const OPXTexture* t) { return t->trimmed ? t->gridH : t->height; }

static void texture_part(const OPXTexture* t, OPXRect src, OPXRect* from, OPXRect* kept) {
    if (t->trimmed) opx_sheet_trimmed(&t->sheet, t->trimmed, t->trimmedCount, src, from, kept);
    else *from = *kept = src;
}

void opx_texture_part(const OPXSpriteRenderer* r, OPXTextureHandle texture, OPXRect src, OPXRect* from, OPXRect* kept) {
    *from = *kept = src;
    if (texture.id < OPX_MAX_TEXTURES && r->textures[texture.id].used) texture_part(&r->textures[texture.id], src, from, kept);
}

// What is in a .dds file: where its largest picture starts, and how it is packed
static bool read_dds(const OPXSpriteRenderer* r, const unsigned char* f, size_t size, int* w, int* h, VkFormat* format, size_t* from, size_t* bytes) {
    #define WORD(at) ((uint32_t)f[at] | (uint32_t)f[(at) + 1] << 8 | (uint32_t)f[(at) + 2] << 16 | (uint32_t)f[(at) + 3] << 24)
    if (size < 128 || memcmp(f, "DDS ", 4) != 0) return false;
    const uint32_t high = WORD(12), wide = WORD(16), kind = WORD(84);
    *from = 128;
    int block = 0;
    if (kind == 0x31545844) { *format = VK_FORMAT_BC1_RGBA_UNORM_BLOCK; block = 8; }         // DXT1
    else if (kind == 0x35545844) { *format = VK_FORMAT_BC3_UNORM_BLOCK; block = 16; }        // DXT5
    else if (kind == 0x30315844 && size >= 148) {                                            // DX10: it says more
        *from = 148;
        const uint32_t dxgi = WORD(128);
        if (dxgi == 71 || dxgi == 72) { *format = VK_FORMAT_BC1_RGBA_UNORM_BLOCK; block = 8; }
        if (dxgi == 77 || dxgi == 78) { *format = VK_FORMAT_BC3_UNORM_BLOCK; block = 16; }
        if (dxgi == 98 || dxgi == 99) { *format = VK_FORMAT_BC7_UNORM_BLOCK; block = 16; }
    }
    #undef WORD
    if (!block || wide < 1 || high < 1 || wide > 16384 || high > 16384) return false;
    if (texture_format(r) == VK_FORMAT_R8G8B8A8_SRGB)
        *format = *format == VK_FORMAT_BC1_RGBA_UNORM_BLOCK ? VK_FORMAT_BC1_RGBA_SRGB_BLOCK : *format == VK_FORMAT_BC3_UNORM_BLOCK ? VK_FORMAT_BC3_SRGB_BLOCK : VK_FORMAT_BC7_SRGB_BLOCK;
    *w = (int)wide; *h = (int)high;
    *bytes = (size_t)((wide + 3) / 4) * ((high + 3) / 4) * (size_t)block;
    return size - *from >= *bytes;
}

OPXTextureHandle opx_texture_load_dds(OPXSpriteRenderer* r, const char* path) {
    size_t size = 0, from = 0, bytes = 0;
    int w = 0, h = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    unsigned char* file = opx_vk_read_file(path, &size);
    const bool good = file && read_dds(r, file, size, &w, &h, &format, &from, &bytes);
    VkPhysicalDeviceFeatures can;
    vkGetPhysicalDeviceFeatures(r->physicalDevice, &can);
    uint32_t slot = 0;
    while (slot < OPX_MAX_TEXTURES && r->textures[slot].used) slot++;
    OPXTexture t = {0};
    const char* wrong = !file ? "it cannot be read" : !good ? "only BC1, BC3 and BC7 can be used, and the file has to be whole"
                      : !can.textureCompressionBC ? "this graphics card cannot read compressed pictures; keep a PNG for it" : slot == OPX_MAX_TEXTURES ? "there are too many textures" : NULL;
    if (!wrong && !opx_vk_create_image(r->device, r->physicalDevice, r->queue, r->commandPool, w, h, format, file + from, bytes, &t.image, &t.memory, &t.view))
        wrong = "the graphics card has no room";
    if (!wrong && !make_set(r, t.view, &t.set)) {
        vkDestroyImageView(r->device, t.view, NULL);
        vkDestroyImage(r->device, t.image, NULL);
        vkFreeMemory(r->device, t.memory, NULL);
        wrong = "the graphics card has no room";
    }
    free(file);
    if (wrong) {
        fprintf(stderr, "[Opxium Sprites] Cannot load %s: %s\n", path, wrong);
        return OPX_INVALID_TEXTURE;
    }
    t.used = true;
    t.width = w;
    t.height = h;
    t.bytes = bytes;
    r->textures[slot] = t;
    return (OPXTextureHandle){slot};
}

OPXTextureHandle opx_texture_load(OPXSpriteRenderer* r, const char* path) {
    int w, h, channels;
    unsigned char* pixels = stbi_load(path, &w, &h, &channels, 4);
    if (!pixels) {
        fprintf(stderr, "[Opxium Sprites] Cannot load %s: %s\n", path, stbi_failure_reason());
        return OPX_INVALID_TEXTURE;
    }
    OPXTextureHandle handle = opx_texture_create(r, w, h, pixels);
    stbi_image_free(pixels);
    return handle;
}

bool opx_texture_reload(OPXSpriteRenderer* r, OPXTextureHandle texture, const char* path) {
    int w, h, channels;
    unsigned char* pixels = stbi_load(path, &w, &h, &channels, 4);
    bool ok = pixels && opx_texture_replace(r, texture, w, h, pixels);
    stbi_image_free(pixels);
    return ok;
}

void opx_texture_destroy(OPXSpriteRenderer* r, OPXTextureHandle texture) {
    if (texture.id >= OPX_MAX_TEXTURES || !r->textures[texture.id].used) return;
    release_texture(r, &r->textures[texture.id]);
}

bool opx_texture_place(const OPXSpriteRenderer* r, OPXTextureHandle texture, OPXRect* place, int* imageWidth, int* imageHeight) {
    if (texture.id >= OPX_MAX_TEXTURES || !r->textures[texture.id].used) return false;
    const OPXTexture* t = &r->textures[texture.id];
    bool paged = t->page > 0;
    if (place) *place = (OPXRect){(float)t->atlasX, (float)t->atlasY, (float)t->width, (float)t->height};
    if (imageWidth) *imageWidth = paged ? r->pages[t->page - 1].size : t->width;
    if (imageHeight) *imageHeight = paged ? r->pages[t->page - 1].size : t->height;
    return true;
}

int opx_atlas_pages(const OPXSpriteRenderer* r) {
    int n = 0;
    for (int i = 0; i < OPX_ATLAS_MAX_PAGES; i++) n += r->pages[i].used;
    return n;
}

bool opx_texture_size(const OPXSpriteRenderer* r, OPXTextureHandle texture, int* width, int* height) {
    if (texture.id >= OPX_MAX_TEXTURES || !r->textures[texture.id].used) return false;
    if (width) *width = seen_width(&r->textures[texture.id]);
    if (height) *height = seen_height(&r->textures[texture.id]);
    return true;
}

// ── Shaders ───────────────────────────────────────────────────────────────────

OPXShaderHandle opx_shader_load(OPXSpriteRenderer* r, const char* fragSpvPath) {
    for (uint32_t i = 1; i < OPX_MAX_SHADERS; i++) {
        if (r->pipelines[i]) continue;
        if (!create_pipelines(r, fragSpvPath, &r->pipelines[i], &r->glowPipelines[i])) return OPX_DEFAULT_SHADER;
        free(r->shaderPaths[i]);
        r->shaderPaths[i] = copy_string(fragSpvPath);
        return (OPXShaderHandle){i};
    }
    fprintf(stderr, "[Opxium Sprites] %s is not used: there is room for %d shaders, one of them the engine's own\n", fragSpvPath, OPX_MAX_SHADERS);
    return OPX_DEFAULT_SHADER;
}

bool opx_shader_reload(OPXSpriteRenderer* r, OPXShaderHandle shader, const char* fragSpvPath) {
    VkPipeline fresh, freshGlow;
    if (shader.id == 0 || shader.id >= OPX_MAX_SHADERS || !create_pipelines(r, fragSpvPath, &fresh, &freshGlow)) return false;
    vkDeviceWaitIdle(r->device);
    if (r->pipelines[shader.id]) vkDestroyPipeline(r->device, r->pipelines[shader.id], NULL);
    if (r->glowPipelines[shader.id]) vkDestroyPipeline(r->device, r->glowPipelines[shader.id], NULL);
    r->pipelines[shader.id]     = fresh;
    r->glowPipelines[shader.id] = freshGlow;
    drop_blends(r, shader.id);   // made again when next used
    if (r->tilePipelines[shader.id]) vkDestroyPipeline(r->device, r->tilePipelines[shader.id], NULL);
    r->tilePipelines[shader.id] = VK_NULL_HANDLE;   // made again when tiles next use it
    free(r->shaderPaths[shader.id]);
    r->shaderPaths[shader.id] = copy_string(fragSpvPath);
    return true;
}

// ── Drawing ───────────────────────────────────────────────────────────────────

void opx_sprites_begin(OPXSpriteRenderer* r, uint32_t frameIndex, float screenWidth, float screenHeight) {
    r->frame        = frameIndex % OPX_SPRITE_FRAMES;
    r->count        = 0;
    r->culledNow    = 0;
    r->tileQueueCount = 0;
    r->frameCounter++;
    // Chunk buffers replaced or let go of more frames ago than are in flight are no longer read
    uint32_t kept = 0;
    for (uint32_t i = 0; i < r->graveCount; i++) {
        if (r->frameCounter - r->graveyard[i].frame > OPX_SPRITE_FRAMES + 1) {
            vkDestroyBuffer(r->device, r->graveyard[i].buffer, NULL);
            vkFreeMemory(r->device, r->graveyard[i].memory, NULL);
        } else {
            r->graveyard[kept++] = r->graveyard[i];
        }
    }
    r->graveCount = kept;
    r->viewCount = 0;
    opx_sprites_view(r, (OPXRect){0, 0, screenWidth, screenHeight});
}

OPXSpriteDraw opx_sprite(OPXTextureHandle texture, float x, float y) {
    OPXSpriteDraw s = {0};
    s.texture = texture;
    s.pos     = vec2(x, y);
    s.origin  = vec2(0.5f, 0.5f);
    for (int i = 0; i < 4; i++) s.color[i] = 255;
    s.layer   = OPX_LAYER_OBJECTS;
    return s;
}

OPXSpriteDraw opx_sprite_frame(OPXTextureHandle texture, const OPXSpriteSheet* sheet, int frame,
                               float x, float y, float scale) {
    OPXSpriteDraw s = opx_sprite(texture, x, y);
    s.src  = opx_sheet_frame(sheet, frame);
    s.size = vec2(s.src.w * scale, s.src.h * scale);
    return s;
}

// False if the sprite cannot touch the screen, whichever way it is turned
static bool on_screen(const OPXSpriteRenderer* r, const OPXSpriteDraw* s, int texW, int texH) {
    float w = s->size.x, h = s->size.y;
    if (w == 0.0f && h == 0.0f) {
        w = s->src.w != 0.0f || s->src.h != 0.0f ? s->src.w : (float)texW;
        h = s->src.w != 0.0f || s->src.h != 0.0f ? s->src.h : (float)texH;
    }
    float ox = s->origin.x * w, oy = s->origin.y * h;
    float left = -ox, right = w - ox, top = -oy, bottom = h - oy;
    if (s->rotation != 0.0f) {   // a circle round the origin holds every turn of it
        float rx = fmaxf(fabsf(left), fabsf(right)), ry = fmaxf(fabsf(top), fabsf(bottom));
        float radius = sqrtf(rx * rx + ry * ry);
        left = top = -radius;
        right = bottom = radius;
    }
    return s->pos.x + fmaxf(left, right) >= 0.0f && s->pos.x + fminf(left, right) <= r->screenWidth &&
           s->pos.y + fmaxf(top, bottom) >= 0.0f && s->pos.y + fminf(top, bottom) <= r->screenHeight;
}

void opx_sprite_draw(OPXSpriteRenderer* r, const OPXSpriteDraw* sprite) {
    // What has no picture or cannot be seen is not kept, so it costs nothing more
    if (sprite->texture.id >= OPX_MAX_TEXTURES || !r->textures[sprite->texture.id].used) return;
    const OPXTexture* tex = &r->textures[sprite->texture.id];
    if (r->screenWidth > 0.0f && !on_screen(r, sprite, seen_width(tex), seen_height(tex))) {
        r->culledNow++;
        return;
    }
    if (r->count >= r->capacity) {   // more than ever before: make room, there is no limit
        uint32_t bigger = r->capacity ? r->capacity * 2 : OPX_MAX_SPRITES;
        OPXSpriteDraw* grown = realloc(r->drawQueue, sizeof(OPXSpriteDraw) * bigger);
        if (!grown) return;
        r->drawQueue = grown;
        r->capacity = bigger;
    }
    r->drawQueue[r->count++] = *sprite;
}

void opx_sprites_rect(OPXSpriteRenderer* r, float x, float y, float w, float h,
                      uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca, int layer, float depth) {
    OPXSpriteDraw s = opx_sprite(r->whiteTexture, x, y);
    s.src    = (OPXRect){0, 0, 1, 1};
    s.size   = vec2(w, h);
    s.origin = vec2(0, 0);
    s.color[0] = cr; s.color[1] = cg; s.color[2] = cb; s.color[3] = ca;
    s.layer  = layer;
    s.depth  = depth;
    opx_sprite_draw(r, &s);
}

int opx_sprite_compare(const OPXSpriteDraw* a, uint32_t seqA, const OPXSpriteDraw* b, uint32_t seqB) {
    if (a->layer != b->layer) return a->layer < b->layer ? -1 : 1;
    if (a->depth != b->depth) return a->depth < b->depth ? -1 : 1;
    if (seqA != seqB) return seqA < seqB ? -1 : 1;
    return 0;
}

// Sorting compares one number instead of following pointers: the layer in the top half, the depth
// in the bottom (its bits turned so that integer order is float order). The submission order
// breaks ties, as opx_sprite_compare does.
typedef struct { uint64_t key; uint32_t seq; uint32_t pad; } SortEntry;

static uint64_t sort_key(const OPXSpriteDraw* s) {
    int layer = s->layer < -32768 ? -32768 : s->layer > 32767 ? 32767 : s->layer;
    float depth = s->depth == 0.0f ? 0.0f : s->depth;   // -0 sorts as 0
    uint32_t bits;
    memcpy(&bits, &depth, sizeof(bits));
    bits = (bits & 0x80000000u) ? ~bits : bits | 0x80000000u;
    return ((uint64_t)(uint32_t)(layer + 32768) << 32) | bits;
}

// Least significant byte first, each pass stable, so sprites with the same layer and depth keep
// the order they were queued in. A byte that is the same in every key (most of the layer's) is
// skipped. `spare` has room for `count` entries; the result ends up in `entries`.
static void radix_sort(SortEntry* entries, SortEntry* spare, uint32_t count) {
    SortEntry* from = entries;
    SortEntry* to = spare;
    for (int shift = 0; shift < 64; shift += 8) {
        uint32_t counts[256] = {0};
        for (uint32_t i = 0; i < count; i++) counts[(from[i].key >> shift) & 0xFF]++;
        if (counts[(from[0].key >> shift) & 0xFF] == count) continue;   // all alike: nothing to do
        uint32_t sum = 0;
        for (int b = 0; b < 256; b++) { uint32_t c = counts[b]; counts[b] = sum; sum += c; }
        for (uint32_t i = 0; i < count; i++) to[counts[(from[i].key >> shift) & 0xFF]++] = from[i];
        SortEntry* t = from; from = to; to = t;
    }
    if (from != entries) memcpy(entries, from, sizeof(SortEntry) * count);
}

// ── Tiles kept on the GPU ─────────────────────────────────────────────────────

bool opx_tiles_on_gpu(const OPXSpriteRenderer* r) { return r && r->device && !r->tilesOff; }

static void bury(OPXSpriteRenderer* r, VkBuffer buffer, VkDeviceMemory memory) {
    if (!buffer && !memory) return;
    if (r->graveCount == r->graveCapacity) {
        uint32_t bigger = r->graveCapacity ? r->graveCapacity * 2 : 64;
        void* grown = realloc(r->graveyard, sizeof(*r->graveyard) * bigger);
        if (!grown) {   // no room to wait: wait for the GPU instead
            vkDeviceWaitIdle(r->device);
            if (buffer) vkDestroyBuffer(r->device, buffer, NULL);
            if (memory) vkFreeMemory(r->device, memory, NULL);
            return;
        }
        r->graveyard = grown;
        r->graveCapacity = bigger;
    }
    r->graveyard[r->graveCount].buffer = buffer;
    r->graveyard[r->graveCount].memory = memory;
    r->graveyard[r->graveCount].frame  = r->frameCounter;
    r->graveCount++;
}

static void let_go(OPXSpriteRenderer* r, OPXTileChunk* c) {
    bury(r, c->buffer, c->memory);
    free(c->runs);
    memset(c, 0, sizeof(*c));
}

int opx_tile_chunk_find(OPXSpriteRenderer* r, const void* owner, int cx, int cy, uint64_t hash) {
    for (int i = 0; i < OPX_TILE_CHUNKS_KEPT; i++) {
        OPXTileChunk* c = &r->chunks[i];
        if (c->used && c->owner == owner && c->cx == cx && c->cy == cy) {
            if (c->hash != hash) return -1;
            c->lastFrame = r->frameCounter;
            return i;
        }
    }
    return -1;
}

int opx_tile_chunk_keep(OPXSpriteRenderer* r, const void* owner, int cx, int cy, uint64_t hash,
                        const OPXTileInstance* tiles, uint32_t count, const OPXTileRun* runs, int runCount) {
    // The same place made before from other tiles, else a free slot, else the one unseen longest
    int slot = -1, oldest = -1;
    for (int i = 0; i < OPX_TILE_CHUNKS_KEPT; i++) {
        OPXTileChunk* c = &r->chunks[i];
        if (c->used && c->owner == owner && c->cx == cx && c->cy == cy) { slot = i; break; }
        if (!c->used) { if (slot < 0) slot = i; continue; }
        if (c->lastFrame < r->frameCounter && (oldest < 0 || c->lastFrame < r->chunks[oldest].lastFrame)) oldest = i;
    }
    if (slot < 0) slot = oldest;
    if (slot < 0) return -1;   // every kept chunk is on screen now
    OPXTileChunk* c = &r->chunks[slot];
    if (c->used) let_go(r, c);

    OPXTileRun* runCopy = malloc(sizeof(OPXTileRun) * (size_t)(runCount > 0 ? runCount : 1));
    if (!runCopy) return -1;
    memcpy(runCopy, runs, sizeof(OPXTileRun) * (size_t)runCount);
    if (count > 0) {
        VkDeviceSize bytes = sizeof(OPXTileInstance) * (VkDeviceSize)count;
        if (!opx_vk_create_buffer(r->device, r->physicalDevice, bytes, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                  &c->buffer, &c->memory)) {
            free(runCopy);
            memset(c, 0, sizeof(*c));
            return -1;
        }
        void* mapped;
        vkMapMemory(r->device, c->memory, 0, bytes, 0, &mapped);
        memcpy(mapped, tiles, (size_t)bytes);
        vkUnmapMemory(r->device, c->memory);
    }
    c->used      = true;
    c->owner     = owner;
    c->cx        = cx;
    c->cy        = cy;
    c->hash      = hash;
    c->lastFrame = r->frameCounter;
    c->count     = count;
    c->runs      = runCopy;
    c->runCount  = runCount;
    return slot;
}

void opx_tile_chunk_draw(OPXSpriteRenderer* r, int chunk, const OPXTileLook* look, int layer) {
    if (chunk < 0 || chunk >= OPX_TILE_CHUNKS_KEPT || !r->chunks[chunk].used || r->chunks[chunk].count == 0) return;
    if (r->tileQueueCount == r->tileQueueCapacity) {
        uint32_t bigger = r->tileQueueCapacity ? r->tileQueueCapacity * 2 : 64;
        struct OPXTileDrawItem* grown = realloc(r->tileQueue, sizeof(*grown) * bigger);
        if (!grown) return;
        r->tileQueue = grown;
        r->tileQueueCapacity = bigger;
    }
    r->tileQueue[r->tileQueueCount++] = (struct OPXTileDrawItem){chunk, layer, *look};
}

static VkPipeline tile_pipeline(OPXSpriteRenderer* r, uint32_t shader) {
    if (shader >= OPX_MAX_SHADERS || !r->pipelines[shader] || !r->shaderPaths[shader]) shader = 0;
    if (!r->tilePipelines[shader] &&
        !create_pipeline_from(r, r->tileVertPath, r->shaderPaths[shader], OPX_BLEND_ALPHA, true, &r->tilePipelines[shader])) {
        fprintf(stderr, "[Opxium Sprites] Cannot make the tile shader; tiles are drawn as sprites from now on\n");
        r->tilesOff = true;
        return VK_NULL_HANDLE;
    }
    return r->tilePipelines[shader];
}

static uint32_t record_tile_item(OPXSpriteRenderer* r, VkCommandBuffer cmd, const struct OPXTileDrawItem* item) {
    const OPXTileChunk* c = &r->chunks[item->chunk];
    const OPXTileLook* l = &item->look;
    if (!c->used || l->texture.id >= OPX_MAX_TEXTURES || !r->textures[l->texture.id].used) return 0;
    const OPXTexture* tex = &r->textures[l->texture.id];
    bool paged = tex->page > 0;
    TilePush push = {0};
    push.base.screen[0] = r->screenWidth;
    push.base.screen[1] = r->screenHeight;
    push.base.time      = r->time;
    push.camera[0] = l->camera.x;   push.camera[1] = l->camera.y;
    push.middle[0] = l->middle.x;   push.middle[1] = l->middle.y;
    push.zoom        = l->zoom;
    push.tileSize    = l->tileSize;
    push.heightScale = l->heightScale;
    push.frameCount  = (float)l->frameCount;
    push.cell[0]   = (float)l->cellW;               push.cell[1]   = (float)l->cellH;
    push.stride[0] = (float)(l->cellW + l->spacing); push.stride[1] = (float)(l->cellH + l->spacing);
    push.start[0]  = (float)(l->margin + tex->atlasX); push.start[1] = (float)(l->margin + tex->atlasY);
    push.image[0]  = paged ? (float)r->pages[tex->page - 1].size : (float)tex->width;
    push.image[1]  = paged ? (float)r->pages[tex->page - 1].size : (float)tex->height;
    push.columns   = (float)(l->columns > 0 ? l->columns : 1);

    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &c->buffer, &offset);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipelineLayout, 0, 1, &tex->set, 0, NULL);
    vkCmdPushConstants(cmd, r->pipelineLayout, PUSH_STAGES, 0, sizeof(push), &push);
    VkPipeline bound = VK_NULL_HANDLE;
    uint32_t drawn = 0;
    for (int i = 0; i < c->runCount; i++) {
        VkPipeline p = tile_pipeline(r, c->runs[i].shader);
        if (!p) return drawn;
        if (p != bound) { vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, p); bound = p; }
        vkCmdDraw(cmd, 6, c->runs[i].count, 0, c->runs[i].first);
        r->drawCalls++;
        drawn += c->runs[i].count;
    }
    return drawn;
}

static void emit_sprite(const OPXSpriteRenderer* r, const OPXSpriteDraw* s, const OPXTexture* tex, SpriteInstance* out) {
    const int texW = seen_width(tex), texH = seen_height(tex);
    const float pageW = tex->page > 0 ? (float)r->pages[tex->page - 1].size : (float)tex->width;
    const float pageH = tex->page > 0 ? (float)r->pages[tex->page - 1].size : (float)tex->height;
    const float ox = (float)tex->atlasX, oy = (float)tex->atlasY;
    // As opx_sprite() leaves them: no part chosen means all of it, no size means its own
    OPXRect src = s->src;
    if (src.w == 0.0f && src.h == 0.0f) src = (OPXRect){0, 0, (float)texW, (float)texH};
    Vec2 size = s->size;
    if (size.x == 0.0f && size.y == 0.0f) size = vec2(src.w, src.h);

    out->pos[0] = s->pos.x;
    out->pos[1] = s->pos.y;
    out->size[0] = size.x;
    out->size[1] = size.y;
    out->origin[0] = s->origin.x * size.x;
    out->origin[1] = s->origin.y * size.y;
    out->rotation = s->rotation;
    out->flip = (float)((s->flipX ? 1 : 0) | (s->flipY ? 2 : 0) | (s->solid ? 4 : 0));
    OPXRect from, kept;
    texture_part(tex, src, &from, &kept);
    out->rect[0] = (ox + from.x) / pageW;
    out->rect[1] = (oy + from.y) / pageH;
    out->rect[2] = (ox + from.x + from.w) / pageW;
    out->rect[3] = (oy + from.y + from.h) / pageH;
    out->kept[0] = (ox + kept.x) / pageW;
    out->kept[1] = (oy + kept.y) / pageH;
    out->kept[2] = (ox + kept.x + kept.w) / pageW;
    out->kept[3] = (oy + kept.y + kept.h) / pageH;
    for (int i = 0; i < 3; i++)
        out->color[i] = r->srgbTarget ? r->srgbTable[s->color[i]] : (float)s->color[i] / 255.0f;
    out->color[3] = (float)s->color[3] / 255.0f;
}

void opx_sprites_record_one(const OPXSpriteRenderer* r, VkCommandBuffer cmd, VkBuffer buffer, VkDeviceSize at, uint32_t shader,
                            VkDescriptorSet set, const float screen[2], const float params[4]) {
    const uint32_t id = shader < OPX_MAX_SHADERS && r->pipelines[shader] ? shader : 0;
    SpritePush push = {.screen = {screen[0], screen[1]}, .time = r->time, .srgb = r->srgbTarget ? 1.0f : 0.0f};
    memcpy(push.params, params, sizeof(push.params));
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipelines[id]);
    vkCmdPushConstants(cmd, r->pipelineLayout, PUSH_STAGES, 0, sizeof(push), &push);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipelineLayout, 0, 1, &set, 0, NULL);
    vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &at);
    vkCmdDraw(cmd, 6, 1, 0, 0);
}

void opx_sprites_record_picture(OPXSpriteRenderer* r, VkCommandBuffer cmd, VkExtent2D extent, VkDescriptorSet set,
                                OPXShaderHandle shader, const float params[4]) {
    if (!r->mapped[r->frame] || r->vertexCapacity[r->frame] == 0) return;
    const uint32_t spare = r->vertexCapacity[r->frame];   // the one place no sprite uses
    ((SpriteInstance*)r->mapped[r->frame])[spare] = (SpriteInstance){
        .size = {r->screenWidth, r->screenHeight}, .rect = {0, 0, 1, 1}, .color = {1, 1, 1, 1}, .kept = {0, 0, 1, 1}};
    const uint32_t id = shader.id < OPX_MAX_SHADERS && r->pipelines[shader.id] ? shader.id : 0;
    const VkViewport viewport = {0.0f, 0.0f, (float)extent.width, (float)extent.height, 0.0f, 1.0f};
    const VkRect2D scissor = {{0, 0}, extent};
    const VkDeviceSize offset = 0;
    SpritePush push = {{r->screenWidth, r->screenHeight}, r->time, r->srgbTarget ? 1.0f : 0.0f, {params[0], params[1], params[2], params[3]}};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipelines[id]);
    vkCmdBindVertexBuffers(cmd, 0, 1, &r->vertexBuffers[r->frame], &offset);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipelineLayout, 0, 1, &set, 0, NULL);
    vkCmdPushConstants(cmd, r->pipelineLayout, PUSH_STAGES, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 6, 1, 0, spare);
    r->drawCalls++;
}

void opx_sprite_outline(OPXSpriteRenderer* r, const OPXSpriteDraw* sprite, uint32_t color, float thickness) {
    static const float AROUND[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0.7f, 0.7f}, {-0.7f, 0.7f}, {0.7f, -0.7f}, {-0.7f, -0.7f}};
    OPXSpriteDraw s = *sprite;
    s.solid = true;
    s.glow = false;
    s.blend = OPX_BLEND_ALPHA;
    s.shader = OPX_DEFAULT_SHADER;
    s.color[0] = (uint8_t)(color >> 16);
    s.color[1] = (uint8_t)(color >> 8);
    s.color[2] = (uint8_t)color;
    for (int i = 0; i < 8; i++) {
        s.pos = vec2(sprite->pos.x + AROUND[i][0] * thickness, sprite->pos.y + AROUND[i][1] * thickness);
        opx_sprite_draw(r, &s);
    }
}

void opx_sprites_view(OPXSpriteRenderer* r, OPXRect part) {
    if (r->viewCount > OPX_MAX_VIEWS) return;
    r->views[r->viewCount].part = part;
    r->views[r->viewCount].sprites = r->count;
    r->views[r->viewCount++].tiles = r->tileQueueCount;
    r->screenWidth  = part.w;
    r->screenHeight = part.h;
}

// One view: the sprites and kept tiles that were queued for it. `written` counts through all of them.
static void record_view(OPXSpriteRenderer* r, VkCommandBuffer cmd, int view, float pixels, VkExtent2D extent, uint32_t* written) {
    const bool last = view + 1 >= r->viewCount;
    const uint32_t first = r->views[view].sprites, end = last ? r->count : r->views[view + 1].sprites;
    uint32_t nextTiles = r->views[view].tiles;
    const uint32_t endTiles = last ? r->tileQueueCount : r->views[view + 1].tiles;
    const OPXRect part = r->views[view].part;
    if (part.w < 1 || part.h < 1) return;
    r->screenWidth  = part.w;
    r->screenHeight = part.h;

    // Kept tiles in layer order, those of one layer in the order they were asked for
    for (uint32_t i = nextTiles + 1; i < endTiles; i++) {
        struct OPXTileDrawItem item = r->tileQueue[i];
        uint32_t j = i;
        while (j > nextTiles && r->tileQueue[j - 1].layer > item.layer) { r->tileQueue[j] = r->tileQueue[j - 1]; j--; }
        r->tileQueue[j] = item;
    }

    // A texture can be freed between queueing a sprite and now, so look again
    SortEntry* entries = r->sortScratch;
    uint32_t visible = 0;
    for (uint32_t i = first; i < end; i++) {
        const OPXSpriteDraw* s = &r->drawQueue[i];
        if (s->texture.id >= OPX_MAX_TEXTURES || !r->textures[s->texture.id].used) continue;
        entries[visible++] = (SortEntry){sort_key(s), i, 0};
    }
    if (visible > 0) radix_sort(entries, entries + r->sortCapacity, visible);
    if (visible > r->vertexCapacity[r->frame] - *written) visible = r->vertexCapacity[r->frame] - *written;

    const VkViewport viewport = {part.x * pixels, part.y * pixels, part.w * pixels, part.h * pixels, 0.0f, 1.0f};
    VkRect2D scissor = {{(int32_t)roundf(part.x * pixels), (int32_t)roundf(part.y * pixels)}, {(uint32_t)roundf(part.w * pixels), (uint32_t)roundf(part.h * pixels)}};
    if (scissor.offset.x < 0) scissor.offset.x = 0;
    if (scissor.offset.y < 0) scissor.offset.y = 0;
    if ((uint32_t)scissor.offset.x >= extent.width || (uint32_t)scissor.offset.y >= extent.height) return;
    if (scissor.extent.width > extent.width - (uint32_t)scissor.offset.x) scissor.extent.width = extent.width - (uint32_t)scissor.offset.x;
    if (scissor.extent.height > extent.height - (uint32_t)scissor.offset.y) scissor.extent.height = extent.height - (uint32_t)scissor.offset.y;
    SpritePush push = {{r->screenWidth, r->screenHeight}, r->time, r->srgbTarget ? 1.0f : 0.0f, {0}};
    const VkDeviceSize offset = 0;
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindVertexBuffers(cmd, 0, 1, &r->vertexBuffers[r->frame], &offset);

    SpriteInstance* instances = r->mapped[r->frame];
    uint32_t at = *written, runStart = at;
    VkDescriptorSet runSet = VK_NULL_HANDLE;   // pictures in one atlas page share it
    VkPipeline runPipeline = VK_NULL_HANDLE;
    for (uint32_t i = 0; i < visible; i++) {
        const OPXSpriteDraw* s = &r->drawQueue[entries[i].seq];
        const OPXTexture* tex = &r->textures[s->texture.id];
        if (nextTiles < endTiles && r->tileQueue[nextTiles].layer <= s->layer) {
            // The kept tiles of this layer, and of any before it, go under its sprites
            if (at > runStart) { vkCmdDraw(cmd, 6, at - runStart, 0, runStart); r->drawCalls++; }
            runStart = at;
            while (nextTiles < endTiles && r->tileQueue[nextTiles].layer <= s->layer)
                r->tilesDrawn += record_tile_item(r, cmd, &r->tileQueue[nextTiles++]);
            vkCmdBindVertexBuffers(cmd, 0, 1, &r->vertexBuffers[r->frame], &offset);
            runPipeline = VK_NULL_HANDLE;   // everything is chosen again for the sprites
            runSet = VK_NULL_HANDLE;
            memset(push.params, 0xFF, sizeof(push.params));   // never equal: pushed again
        }
        const uint32_t shader = s->shader.id < OPX_MAX_SHADERS && r->pipelines[s->shader.id] ? s->shader.id : 0;

        // Sprites in a row that look the same to the GPU go in one draw call
        const VkPipeline pipeline = sprite_pipeline(r, shader, s);
        const bool newShader = pipeline != runPipeline;
        const bool newParams = newShader || memcmp(push.params, s->params, sizeof(push.params)) != 0;
        if (tex->set != runSet || newParams) {
            if (at > runStart) { vkCmdDraw(cmd, 6, at - runStart, 0, runStart); r->drawCalls++; }
            runStart = at;
            if (newShader) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            if (newParams) {
                memcpy(push.params, s->params, sizeof(push.params));
                vkCmdPushConstants(cmd, r->pipelineLayout, PUSH_STAGES, 0, sizeof(push), &push);
            }
            if (tex->set != runSet)
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipelineLayout, 0, 1, &tex->set, 0, NULL);
            runSet      = tex->set;
            runPipeline = pipeline;
        }
        emit_sprite(r, s, tex, &instances[at]);
        at++;
    }
    if (at > runStart) { vkCmdDraw(cmd, 6, at - runStart, 0, runStart); r->drawCalls++; }
    while (nextTiles < endTiles) r->tilesDrawn += record_tile_item(r, cmd, &r->tileQueue[nextTiles++]);
    *written = at;
}

void opx_sprites_record(OPXSpriteRenderer* r, VkCommandBuffer cmd, VkExtent2D extent) {
    r->drawn = r->drawCalls = r->tilesDrawn = 0;
    r->culled = r->culledNow;
    if (r->count == 0 && r->tileQueueCount == 0) return;
    if (r->sortCapacity < r->count) {   // the entries and as many again to sort through
        void* grown = realloc(r->sortScratch, sizeof(SortEntry) * 2 * (size_t)r->capacity);
        if (!grown) return;
        r->sortScratch = grown;
        r->sortCapacity = r->capacity;
    }
    // Room for them all in this frame's vertices; the GPU has finished with this frame's buffer
    if (r->count > r->vertexCapacity[r->frame]) {
        uint32_t room = r->vertexCapacity[r->frame] ? r->vertexCapacity[r->frame] : OPX_MAX_SPRITES;
        while (room < r->count) room *= 2;
        if (!make_vertex_buffer(r, (int)r->frame, room) && !make_vertex_buffer(r, (int)r->frame, OPX_MAX_SPRITES)) return;
    }
    const OPXRect window = r->views[0].part;
    const float pixels = window.w > 0 ? (float)extent.width / window.w : 1.0f;   // the whole window, in pixels to a unit
    uint32_t written = 0;
    for (int v = 0; v < r->viewCount; v++) record_view(r, cmd, v, pixels, extent, &written);
    r->screenWidth  = window.w;
    r->screenHeight = window.h;
    r->drawn = written + r->tilesDrawn;
}
