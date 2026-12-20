#include "opxium/sprite_renderer.h"
#include <stb_image.h>
#include "vk_util.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OPX_SPRITE_VERTEX_CAP (6 * OPX_MAX_SPRITES)

typedef struct {
    float pos[2];
    float uv[2];
    float color[4];
    float rect[4];   // where the frame lies in the texture: left, top, right, bottom
} SpriteVertex;

// What every shader is given besides the vertices. shaders/include/opxium.glsl has the same list.
typedef struct {
    float screen[2];
    float time;
    float unused;
    float params[4];
} SpritePush;

#define PUSH_STAGES (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)

static float srgb_to_linear(float c255) {
    float c = c255 / 255.0f;
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static VkFormat texture_format(const OPXSpriteRenderer* r) {
    return r->srgbTarget ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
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

    VkDescriptorPoolSize poolSize = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, OPX_MAX_TEXTURES + 1};   // one spare, to replace with
    VkDescriptorPoolCreateInfo poolInfo = {0};
    poolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags         = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets       = OPX_MAX_TEXTURES + 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes    = &poolSize;
    if (vkCreateDescriptorPool(r->device, &poolInfo, NULL, &r->descriptorPool) != VK_SUCCESS)
        return false;

    VkPushConstantRange push = {PUSH_STAGES, 0, sizeof(SpritePush)};
    VkPipelineLayoutCreateInfo plInfo = {0};
    plInfo.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plInfo.setLayoutCount         = 1;
    plInfo.pSetLayouts            = &r->descriptorLayout;
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges    = &push;
    return vkCreatePipelineLayout(r->device, &plInfo, NULL, &r->pipelineLayout) == VK_SUCCESS;
}

static bool create_pipeline(OPXSpriteRenderer* r, const char* fragPath, bool glow, VkPipeline* pipeline) {
    VkShaderModule vert = opx_vk_load_shader(r->device, r->vertPath);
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

    VkVertexInputBindingDescription bindingDesc = {0, sizeof(SpriteVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[4] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT,       offsetof(SpriteVertex, pos)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT,       offsetof(SpriteVertex, uv)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SpriteVertex, color)},
        {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(SpriteVertex, rect)},
    };
    VkPipelineVertexInputStateCreateInfo vertexInput = {0};
    vertexInput.sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount   = 1;
    vertexInput.pVertexBindingDescriptions      = &bindingDesc;
    vertexInput.vertexAttributeDescriptionCount = 4;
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
    blendAttachment.dstColorBlendFactor = glow ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.colorBlendOp        = VK_BLEND_OP_ADD;
    blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blendAttachment.alphaBlendOp        = VK_BLEND_OP_ADD;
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

// The shader twice: for sprites that cover what is behind them and for sprites that glow
static bool create_pipelines(OPXSpriteRenderer* r, const char* fragPath, VkPipeline* plain, VkPipeline* glow) {
    *plain = *glow = VK_NULL_HANDLE;
    if (create_pipeline(r, fragPath, false, plain) && create_pipeline(r, fragPath, true, glow)) return true;
    if (*plain) vkDestroyPipeline(r->device, *plain, NULL);
    *plain = *glow = VK_NULL_HANDLE;
    return false;
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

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

    r->renderPass     = renderPass;
    snprintf(r->vertPath, sizeof(r->vertPath), "%s", vertSpvPath);

    r->drawQueue = malloc(sizeof(OPXSpriteDraw) * OPX_MAX_SPRITES);
    if (!r->drawQueue || !create_layout(r) || !create_pipelines(r, fragSpvPath, &r->pipelines[0], &r->glowPipelines[0])) {
        opx_sprites_destroy(r);
        return OPXIUM_ERROR_VULKAN_FAILED;
    }

    const VkDeviceSize bufSize = sizeof(SpriteVertex) * OPX_SPRITE_VERTEX_CAP;
    for (int i = 0; i < OPX_SPRITE_FRAMES; i++) {
        if (!opx_vk_create_buffer(device, physicalDevice, bufSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                  &r->vertexBuffers[i], &r->vertexMemory[i]) ||
            vkMapMemory(device, r->vertexMemory[i], 0, bufSize, 0, &r->mapped[i]) != VK_SUCCESS) {
            r->mapped[i] = NULL;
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
        if (t->view) vkDestroyImageView(r->device, t->view, NULL);
        if (t->image) vkDestroyImage(r->device, t->image, NULL);
        if (t->memory) vkFreeMemory(r->device, t->memory, NULL);
    }
    for (int i = 0; i < OPX_SPRITE_FRAMES; i++) {
        if (r->mapped[i]) vkUnmapMemory(r->device, r->vertexMemory[i]);
        if (r->vertexBuffers[i]) vkDestroyBuffer(r->device, r->vertexBuffers[i], NULL);
        if (r->vertexMemory[i]) vkFreeMemory(r->device, r->vertexMemory[i], NULL);
    }
    for (int i = 0; i < OPX_MAX_SHADERS; i++) {
        if (r->pipelines[i]) vkDestroyPipeline(r->device, r->pipelines[i], NULL);
        if (r->glowPipelines[i]) vkDestroyPipeline(r->device, r->glowPipelines[i], NULL);
    }
    if (r->pipelineLayout) vkDestroyPipelineLayout(r->device, r->pipelineLayout, NULL);
    if (r->descriptorPool) vkDestroyDescriptorPool(r->device, r->descriptorPool, NULL);
    if (r->descriptorLayout) vkDestroyDescriptorSetLayout(r->device, r->descriptorLayout, NULL);
    if (r->sampler) vkDestroySampler(r->device, r->sampler, NULL);
    free(r->drawQueue);
    memset(r, 0, sizeof(*r));
}

// ── Textures ──────────────────────────────────────────────────────────────────

static bool upload_texture(OPXSpriteRenderer* r, OPXTexture* t, int width, int height, const unsigned char* rgba) {
    memset(t, 0, sizeof(*t));
    if (!opx_vk_create_image_rgba(r->device, r->physicalDevice, r->queue, r->commandPool, width, height,
                                  texture_format(r), rgba, &t->image, &t->memory, &t->view))
        return false;

    VkDescriptorSetAllocateInfo setInfo = {0};
    setInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool     = r->descriptorPool;
    setInfo.descriptorSetCount = 1;
    setInfo.pSetLayouts        = &r->descriptorLayout;
    if (vkAllocateDescriptorSets(r->device, &setInfo, &t->set) != VK_SUCCESS) {
        vkDestroyImageView(r->device, t->view, NULL);
        vkDestroyImage(r->device, t->image, NULL);
        vkFreeMemory(r->device, t->memory, NULL);
        memset(t, 0, sizeof(*t));
        return false;
    }

    VkDescriptorImageInfo imageInfo = {r->sampler, t->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write = {0};
    write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet          = t->set;
    write.descriptorCount = 1;
    write.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo      = &imageInfo;
    vkUpdateDescriptorSets(r->device, 1, &write, 0, NULL);

    t->used   = true;
    t->width  = width;
    t->height = height;
    return true;
}

OPXTextureHandle opx_texture_create(OPXSpriteRenderer* r, int width, int height, const unsigned char* rgba) {
    if (width <= 0 || height <= 0 || !rgba) return OPX_INVALID_TEXTURE;

    uint32_t slot = OPX_MAX_TEXTURES;
    for (uint32_t i = 0; i < OPX_MAX_TEXTURES; i++) {
        if (!r->textures[i].used) { slot = i; break; }
    }
    if (slot == OPX_MAX_TEXTURES) {
        fprintf(stderr, "[Opxium Sprites] Out of texture slots (max %d)\n", OPX_MAX_TEXTURES);
        return OPX_INVALID_TEXTURE;
    }
    return upload_texture(r, &r->textures[slot], width, height, rgba) ? (OPXTextureHandle){slot} : OPX_INVALID_TEXTURE;
}

static void release_texture(OPXSpriteRenderer* r, OPXTexture* t) {
    vkDeviceWaitIdle(r->device); // a frame in flight may still be sampling it
    vkFreeDescriptorSets(r->device, r->descriptorPool, 1, &t->set);
    vkDestroyImageView(r->device, t->view, NULL);
    vkDestroyImage(r->device, t->image, NULL);
    vkFreeMemory(r->device, t->memory, NULL);
    memset(t, 0, sizeof(*t));
}

bool opx_texture_replace(OPXSpriteRenderer* r, OPXTextureHandle texture, int width, int height, const unsigned char* rgba) {
    if (texture.id >= OPX_MAX_TEXTURES || !r->textures[texture.id].used || width <= 0 || height <= 0 || !rgba) return false;
    OPXTexture fresh;
    if (!upload_texture(r, &fresh, width, height, rgba)) return false;   // the old picture stays
    release_texture(r, &r->textures[texture.id]);
    r->textures[texture.id] = fresh;
    return true;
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

bool opx_texture_size(const OPXSpriteRenderer* r, OPXTextureHandle texture, int* width, int* height) {
    if (texture.id >= OPX_MAX_TEXTURES || !r->textures[texture.id].used) return false;
    if (width) *width = r->textures[texture.id].width;
    if (height) *height = r->textures[texture.id].height;
    return true;
}

// ── Shaders ───────────────────────────────────────────────────────────────────

OPXShaderHandle opx_shader_load(OPXSpriteRenderer* r, const char* fragSpvPath) {
    for (uint32_t i = 1; i < OPX_MAX_SHADERS; i++) {
        if (r->pipelines[i]) continue;
        if (!create_pipelines(r, fragSpvPath, &r->pipelines[i], &r->glowPipelines[i])) return OPX_DEFAULT_SHADER;
        return (OPXShaderHandle){i};
    }
    fprintf(stderr, "[Opxium Sprites] Out of shader slots (max %d)\n", OPX_MAX_SHADERS);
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
    return true;
}

// ── Drawing ───────────────────────────────────────────────────────────────────

void opx_sprites_begin(OPXSpriteRenderer* r, uint32_t frameIndex, float screenWidth, float screenHeight) {
    r->frame        = frameIndex % OPX_SPRITE_FRAMES;
    r->count        = 0;
    r->screenWidth  = screenWidth;
    r->screenHeight = screenHeight;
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

void opx_sprite_draw(OPXSpriteRenderer* r, const OPXSpriteDraw* sprite) {
    if (r->count >= OPX_MAX_SPRITES) return;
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

typedef struct { const OPXSpriteDraw* sprite; uint32_t seq; } SortEntry;

static int compare_entries(const void* pa, const void* pb) {
    const SortEntry* a = pa; const SortEntry* b = pb;
    return opx_sprite_compare(a->sprite, a->seq, b->sprite, b->seq);
}

static void emit_sprite(const OPXSpriteRenderer* r, const OPXSpriteDraw* sprite, int texW, int texH,
                        SpriteVertex* out) {
    // As opx_sprite() leaves them: no part chosen means all of it, no size means its own
    OPXSpriteDraw whole = *sprite;
    const OPXSpriteDraw* s = &whole;
    if (whole.src.w == 0.0f && whole.src.h == 0.0f) whole.src = (OPXRect){0, 0, (float)texW, (float)texH};
    if (whole.size.x == 0.0f && whole.size.y == 0.0f) whole.size = vec2(whole.src.w, whole.src.h);

    float u0 = s->src.x / (float)texW,              v0 = s->src.y / (float)texH;
    float u1 = (s->src.x + s->src.w) / (float)texW, v1 = (s->src.y + s->src.h) / (float)texH;
    const float rect[4] = {u0, v0, u1, v1};
    if (s->flipX) { float t = u0; u0 = u1; u1 = t; }
    if (s->flipY) { float t = v0; v0 = v1; v1 = t; }

    float col[4];
    for (int i = 0; i < 3; i++)
        col[i] = r->srgbTarget ? srgb_to_linear((float)s->color[i]) : (float)s->color[i] / 255.0f;
    col[3] = (float)s->color[3] / 255.0f;

    // Corners relative to the origin, then rotated
    float ox = s->origin.x * s->size.x, oy = s->origin.y * s->size.y;
    float cx[4] = {-ox, s->size.x - ox, s->size.x - ox, -ox};
    float cy[4] = {-oy, -oy, s->size.y - oy, s->size.y - oy};
    float us[4] = {u0, u1, u1, u0};
    float vs[4] = {v0, v0, v1, v1};
    float c = cosf(s->rotation), sn = sinf(s->rotation);

    SpriteVertex corner[4];
    for (int i = 0; i < 4; i++) {
        corner[i].pos[0] = s->pos.x + cx[i] * c - cy[i] * sn;
        corner[i].pos[1] = s->pos.y + cx[i] * sn + cy[i] * c;
        corner[i].uv[0]  = us[i];
        corner[i].uv[1]  = vs[i];
        memcpy(corner[i].color, col, sizeof(col));
        memcpy(corner[i].rect, rect, sizeof(rect));
    }
    static const int order[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; i++) out[i] = corner[order[i]];
}

void opx_sprites_record(OPXSpriteRenderer* r, VkCommandBuffer cmd, VkExtent2D extent) {
    if (r->count == 0) return;

    SortEntry* entries = malloc(sizeof(SortEntry) * r->count);
    if (!entries) return;
    for (uint32_t i = 0; i < r->count; i++) entries[i] = (SortEntry){&r->drawQueue[i], i};
    qsort(entries, r->count, sizeof(SortEntry), compare_entries);

    VkViewport viewport = {0.0f, 0.0f, (float)extent.width, (float)extent.height, 0.0f, 1.0f};
    VkRect2D scissor = {{0, 0}, extent};
    SpritePush push = {{r->screenWidth, r->screenHeight}, r->time, 0.0f, {0}};
    VkDeviceSize offset = 0;

    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindVertexBuffers(cmd, 0, 1, &r->vertexBuffers[r->frame], &offset);

    SpriteVertex* verts = r->mapped[r->frame];
    uint32_t written = 0, runStart = 0;
    uint32_t runTexture = UINT32_MAX;
    VkPipeline runPipeline = VK_NULL_HANDLE;

    for (uint32_t i = 0; i < r->count; i++) {
        const OPXSpriteDraw* s = entries[i].sprite;
        if (s->texture.id >= OPX_MAX_TEXTURES || !r->textures[s->texture.id].used) continue;
        const OPXTexture* tex = &r->textures[s->texture.id];
        const uint32_t shader = s->shader.id < OPX_MAX_SHADERS && r->pipelines[s->shader.id] ? s->shader.id : 0;

        // Sprites in a row that look the same to the GPU go in one draw call
        const VkPipeline pipeline = s->glow ? r->glowPipelines[shader] : r->pipelines[shader];
        const bool newShader = pipeline != runPipeline;
        const bool newParams = newShader || memcmp(push.params, s->params, sizeof(push.params)) != 0;
        if (s->texture.id != runTexture || newParams) {
            if (written > runStart) vkCmdDraw(cmd, written - runStart, 1, runStart, 0);
            runStart = written;
            if (newShader) vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
            if (newParams) {
                memcpy(push.params, s->params, sizeof(push.params));
                vkCmdPushConstants(cmd, r->pipelineLayout, PUSH_STAGES, 0, sizeof(push), &push);
            }
            if (s->texture.id != runTexture)
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipelineLayout, 0, 1, &tex->set, 0, NULL);
            runTexture  = s->texture.id;
            runPipeline = pipeline;
        }
        emit_sprite(r, s, tex->width, tex->height, &verts[written]);
        written += 6;
    }
    if (written > runStart) vkCmdDraw(cmd, written - runStart, 1, runStart, 0);
    free(entries);
}
