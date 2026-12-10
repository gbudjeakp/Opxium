#define STB_TRUETYPE_IMPLEMENTATION
#include "../../vendor/stb_truetype.h"

#include "opxium/ui_renderer.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ATLAS_SIZE        512
#define FONT_BAKE_SIZE    48.0f
#define FIRST_CHAR        32
#define CHAR_COUNT        95
#define WHITE_BLOCK       4

// ── Helpers ───────────────────────────────────────────────────────────────────

static void* read_file(const char* path, size_t* outSize) {
    FILE* f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "[Opxium UI] Cannot open %s (run from the repo root)\n", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    void* data = malloc((size_t)size);
    if (data && fread(data, 1, (size_t)size, f) != (size_t)size) {
        free(data);
        data = NULL;
    }
    fclose(f);
    if (outSize) *outSize = (size_t)size;
    return data;
}

static bool find_memory_type(VkPhysicalDevice phys, uint32_t typeBits, VkMemoryPropertyFlags props,
                             uint32_t* outIndex) {
    VkPhysicalDeviceMemoryProperties mem;
    vkGetPhysicalDeviceMemoryProperties(phys, &mem);
    for (uint32_t i = 0; i < mem.memoryTypeCount; i++) {
        if ((typeBits & (1u << i)) && (mem.memoryTypes[i].propertyFlags & props) == props) {
            *outIndex = i;
            return true;
        }
    }
    return false;
}

static bool create_buffer(VkDevice device, VkPhysicalDevice phys, VkDeviceSize size,
                          VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                          VkBuffer* buffer, VkDeviceMemory* memory) {
    VkBufferCreateInfo info = {0};
    info.sType       = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size        = size;
    info.usage       = usage;
    info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(device, &info, NULL, buffer) != VK_SUCCESS) return false;

    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, *buffer, &req);

    VkMemoryAllocateInfo alloc = {0};
    alloc.sType          = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    if (!find_memory_type(phys, req.memoryTypeBits, props, &alloc.memoryTypeIndex)) return false;
    if (vkAllocateMemory(device, &alloc, NULL, memory) != VK_SUCCESS) return false;
    vkBindBufferMemory(device, *buffer, *memory, 0);
    return true;
}

static VkShaderModule load_shader(VkDevice device, const char* path) {
    size_t size = 0;
    uint32_t* code = read_file(path, &size);
    if (!code) return VK_NULL_HANDLE;

    VkShaderModuleCreateInfo info = {0};
    info.sType    = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    info.codeSize = size;
    info.pCode    = code;

    VkShaderModule module = VK_NULL_HANDLE;
    if (vkCreateShaderModule(device, &info, NULL, &module) != VK_SUCCESS) {
        fprintf(stderr, "[Opxium UI] Failed to create shader module %s\n", path);
        module = VK_NULL_HANDLE;
    }
    free(code);
    return module;
}

static float srgb_to_linear(float c255) {
    float c = c255 / 255.0f;
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

// ── Font atlas ────────────────────────────────────────────────────────────────

static bool create_atlas(OPXUIRenderer* r, VkPhysicalDevice phys, VkQueue queue,
                         VkCommandPool pool, const char* fontPath) {
    size_t ttfSize = 0;
    unsigned char* ttf = read_file(fontPath, &ttfSize);
    if (!ttf) return false;

    unsigned char* pixels = calloc(ATLAS_SIZE * ATLAS_SIZE, 1);
    stbtt_bakedchar* chars = malloc(CHAR_COUNT * sizeof(stbtt_bakedchar));
    if (!pixels || !chars) { free(ttf); free(pixels); free(chars); return false; }

    int usedRows = stbtt_BakeFontBitmap(ttf, 0, FONT_BAKE_SIZE, pixels, ATLAS_SIZE, ATLAS_SIZE,
                                        FIRST_CHAR, CHAR_COUNT, chars);
    if (usedRows <= 0 || usedRows > ATLAS_SIZE - WHITE_BLOCK) {
        fprintf(stderr, "[Opxium UI] Font does not fit in atlas\n");
        free(ttf); free(pixels); free(chars);
        return false;
    }

    stbtt_fontinfo info;
    stbtt_InitFont(&info, ttf, stbtt_GetFontOffsetForIndex(ttf, 0));
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);
    r->ascentRatio = (float)ascent / (float)(ascent - descent);
    free(ttf);

    // White block used by solid rects
    for (int y = ATLAS_SIZE - WHITE_BLOCK; y < ATLAS_SIZE; y++)
        for (int x = ATLAS_SIZE - WHITE_BLOCK; x < ATLAS_SIZE; x++)
            pixels[y * ATLAS_SIZE + x] = 255;
    r->whiteU    = (ATLAS_SIZE - WHITE_BLOCK * 0.5f) / ATLAS_SIZE;
    r->whiteV    = r->whiteU;
    r->atlasSize = ATLAS_SIZE;
    r->bakedChars = chars;

    VkImageCreateInfo imgInfo = {0};
    imgInfo.sType         = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imgInfo.imageType     = VK_IMAGE_TYPE_2D;
    imgInfo.format        = VK_FORMAT_R8_UNORM;
    imgInfo.extent        = (VkExtent3D){ATLAS_SIZE, ATLAS_SIZE, 1};
    imgInfo.mipLevels     = 1;
    imgInfo.arrayLayers   = 1;
    imgInfo.samples       = VK_SAMPLE_COUNT_1_BIT;
    imgInfo.tiling        = VK_IMAGE_TILING_OPTIMAL;
    imgInfo.usage         = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imgInfo.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
    imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(r->device, &imgInfo, NULL, &r->atlasImage) != VK_SUCCESS) { free(pixels); return false; }

    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(r->device, r->atlasImage, &req);
    VkMemoryAllocateInfo alloc = {0};
    alloc.sType          = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    if (!find_memory_type(phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                          &alloc.memoryTypeIndex) ||
        vkAllocateMemory(r->device, &alloc, NULL, &r->atlasMemory) != VK_SUCCESS) {
        free(pixels);
        return false;
    }
    vkBindImageMemory(r->device, r->atlasImage, r->atlasMemory, 0);

    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory stagingMem = VK_NULL_HANDLE;
    const VkDeviceSize bytes = ATLAS_SIZE * ATLAS_SIZE;
    if (!create_buffer(r->device, phys, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                       &staging, &stagingMem)) {
        free(pixels);
        return false;
    }
    void* dst;
    vkMapMemory(r->device, stagingMem, 0, bytes, 0, &dst);
    memcpy(dst, pixels, bytes);
    vkUnmapMemory(r->device, stagingMem);
    free(pixels);

    VkCommandBufferAllocateInfo cbInfo = {0};
    cbInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbInfo.commandPool        = pool;
    cbInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbInfo.commandBufferCount = 1;
    VkCommandBuffer cmd;
    vkAllocateCommandBuffers(r->device, &cbInfo, &cmd);

    VkCommandBufferBeginInfo begin = {0};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmd, &begin);

    VkImageMemoryBarrier barrier = {0};
    barrier.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image               = r->atlasImage;
    barrier.subresourceRange    = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    barrier.oldLayout     = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, NULL, 0, NULL, 1, &barrier);

    VkBufferImageCopy copy = {0};
    copy.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent      = (VkExtent3D){ATLAS_SIZE, ATLAS_SIZE, 1};
    vkCmdCopyBufferToImage(cmd, staging, r->atlasImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

    barrier.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout     = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, NULL, 0, NULL, 1, &barrier);
    vkEndCommandBuffer(cmd);

    VkSubmitInfo submit = {0};
    submit.sType              = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers    = &cmd;
    vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);

    vkFreeCommandBuffers(r->device, pool, 1, &cmd);
    vkDestroyBuffer(r->device, staging, NULL);
    vkFreeMemory(r->device, stagingMem, NULL);

    VkImageViewCreateInfo viewInfo = {0};
    viewInfo.sType            = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image            = r->atlasImage;
    viewInfo.viewType         = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format           = VK_FORMAT_R8_UNORM;
    viewInfo.subresourceRange = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(r->device, &viewInfo, NULL, &r->atlasView) != VK_SUCCESS) return false;

    VkSamplerCreateInfo samplerInfo = {0};
    samplerInfo.sType        = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter    = VK_FILTER_LINEAR;
    samplerInfo.minFilter    = VK_FILTER_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    return vkCreateSampler(r->device, &samplerInfo, NULL, &r->sampler) == VK_SUCCESS;
}

// ── Pipeline ──────────────────────────────────────────────────────────────────

static bool create_pipeline(OPXUIRenderer* r, VkRenderPass renderPass,
                            const char* vertPath, const char* fragPath) {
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

    VkDescriptorPoolSize poolSize = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1};
    VkDescriptorPoolCreateInfo poolInfo = {0};
    poolInfo.sType         = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets       = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes    = &poolSize;
    if (vkCreateDescriptorPool(r->device, &poolInfo, NULL, &r->descriptorPool) != VK_SUCCESS)
        return false;

    VkDescriptorSetAllocateInfo setInfo = {0};
    setInfo.sType              = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    setInfo.descriptorPool     = r->descriptorPool;
    setInfo.descriptorSetCount = 1;
    setInfo.pSetLayouts        = &r->descriptorLayout;
    if (vkAllocateDescriptorSets(r->device, &setInfo, &r->descriptorSet) != VK_SUCCESS)
        return false;

    VkDescriptorImageInfo imageInfo = {r->sampler, r->atlasView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet write = {0};
    write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet          = r->descriptorSet;
    write.descriptorCount = 1;
    write.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo      = &imageInfo;
    vkUpdateDescriptorSets(r->device, 1, &write, 0, NULL);

    VkPushConstantRange push = {VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(float) * 2};
    VkPipelineLayoutCreateInfo plInfo = {0};
    plInfo.sType                  = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plInfo.setLayoutCount         = 1;
    plInfo.pSetLayouts            = &r->descriptorLayout;
    plInfo.pushConstantRangeCount = 1;
    plInfo.pPushConstantRanges    = &push;
    if (vkCreatePipelineLayout(r->device, &plInfo, NULL, &r->pipelineLayout) != VK_SUCCESS)
        return false;

    VkShaderModule vert = load_shader(r->device, vertPath);
    VkShaderModule frag = load_shader(r->device, fragPath);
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

    VkVertexInputBindingDescription bindingDesc = {0, sizeof(OPXUIVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[3] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT,       offsetof(OPXUIVertex, pos)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT,       offsetof(OPXUIVertex, uv)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(OPXUIVertex, color)},
    };
    VkPipelineVertexInputStateCreateInfo vertexInput = {0};
    vertexInput.sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount   = 1;
    vertexInput.pVertexBindingDescriptions      = &bindingDesc;
    vertexInput.vertexAttributeDescriptionCount = 3;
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
    blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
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
    pipelineInfo.renderPass          = renderPass;

    VkResult res = vkCreateGraphicsPipelines(r->device, VK_NULL_HANDLE, 1, &pipelineInfo, NULL, &r->pipeline);
    vkDestroyShaderModule(r->device, vert, NULL);
    vkDestroyShaderModule(r->device, frag, NULL);
    return res == VK_SUCCESS;
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

OpxiumResult opx_uirender_create(OPXUIRenderer* r, VkDevice device, VkPhysicalDevice physicalDevice,
                                 VkQueue queue, VkCommandPool commandPool, VkRenderPass renderPass,
                                 VkFormat swapchainFormat, const char* vertSpvPath,
                                 const char* fragSpvPath, const char* fontPath) {
    memset(r, 0, sizeof(*r));
    r->device     = device;
    r->srgbTarget = swapchainFormat == VK_FORMAT_B8G8R8A8_SRGB ||
                    swapchainFormat == VK_FORMAT_R8G8B8A8_SRGB;

    if (!create_atlas(r, physicalDevice, queue, commandPool, fontPath) ||
        !create_pipeline(r, renderPass, vertSpvPath, fragSpvPath)) {
        opx_uirender_destroy(r);
        return OPXIUM_ERROR_VULKAN_FAILED;
    }

    const VkDeviceSize bufSize = sizeof(OPXUIVertex) * OPX_UI_MAX_VERTICES;
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) {
        if (!create_buffer(device, physicalDevice, bufSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                           &r->vertexBuffers[i], &r->vertexMemory[i]) ||
            vkMapMemory(device, r->vertexMemory[i], 0, bufSize, 0, (void**)&r->mapped[i]) != VK_SUCCESS) {
            opx_uirender_destroy(r);
            return OPXIUM_ERROR_VULKAN_FAILED;
        }
    }

    printf("[Opxium UI] Renderer created\n");
    return OPXIUM_SUCCESS;
}

void opx_uirender_destroy(OPXUIRenderer* r) {
    if (!r->device) return;
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) {
        if (r->mapped[i]) vkUnmapMemory(r->device, r->vertexMemory[i]);
        if (r->vertexBuffers[i]) vkDestroyBuffer(r->device, r->vertexBuffers[i], NULL);
        if (r->vertexMemory[i]) vkFreeMemory(r->device, r->vertexMemory[i], NULL);
    }
    if (r->pipeline) vkDestroyPipeline(r->device, r->pipeline, NULL);
    if (r->pipelineLayout) vkDestroyPipelineLayout(r->device, r->pipelineLayout, NULL);
    if (r->descriptorPool) vkDestroyDescriptorPool(r->device, r->descriptorPool, NULL);
    if (r->descriptorLayout) vkDestroyDescriptorSetLayout(r->device, r->descriptorLayout, NULL);
    if (r->sampler) vkDestroySampler(r->device, r->sampler, NULL);
    if (r->atlasView) vkDestroyImageView(r->device, r->atlasView, NULL);
    if (r->atlasImage) vkDestroyImage(r->device, r->atlasImage, NULL);
    if (r->atlasMemory) vkFreeMemory(r->device, r->atlasMemory, NULL);
    free(r->bakedChars);
    memset(r, 0, sizeof(*r));
}

// ── Batching ──────────────────────────────────────────────────────────────────

void opx_uirender_begin(OPXUIRenderer* r, uint32_t frameIndex, float screenWidth, float screenHeight) {
    r->frame        = frameIndex % OPX_UI_FRAMES_IN_FLIGHT;
    r->vertexCount  = 0;
    r->screenWidth  = screenWidth;
    r->screenHeight = screenHeight;
}

static void push_quad(OPXUIRenderer* r, float x0, float y0, float x1, float y1,
                      float u0, float v0, float u1, float v1,
                      float cr, float cg, float cb, float ca) {
    if (r->vertexCount + 6 > OPX_UI_MAX_VERTICES) return;
    if (r->srgbTarget) {
        cr = srgb_to_linear(cr);
        cg = srgb_to_linear(cg);
        cb = srgb_to_linear(cb);
    } else {
        cr /= 255.0f; cg /= 255.0f; cb /= 255.0f;
    }
    ca /= 255.0f;

    OPXUIVertex* v = &r->mapped[r->frame][r->vertexCount];
    const OPXUIVertex quad[6] = {
        {{x0, y0}, {u0, v0}, {cr, cg, cb, ca}}, {{x1, y0}, {u1, v0}, {cr, cg, cb, ca}},
        {{x1, y1}, {u1, v1}, {cr, cg, cb, ca}}, {{x0, y0}, {u0, v0}, {cr, cg, cb, ca}},
        {{x1, y1}, {u1, v1}, {cr, cg, cb, ca}}, {{x0, y1}, {u0, v1}, {cr, cg, cb, ca}},
    };
    memcpy(v, quad, sizeof(quad));
    r->vertexCount += 6;
}

void opx_uirender_rect(OPXUIRenderer* r, float x, float y, float w, float h,
                       float cr, float cg, float cb, float ca) {
    push_quad(r, x, y, x + w, y + h, r->whiteU, r->whiteV, r->whiteU, r->whiteV, cr, cg, cb, ca);
}

static const stbtt_bakedchar* glyph_for(const OPXUIRenderer* r, unsigned char c) {
    if (c < FIRST_CHAR || c >= FIRST_CHAR + CHAR_COUNT) c = '?';
    return &((const stbtt_bakedchar*)r->bakedChars)[c - FIRST_CHAR];
}

float opx_uirender_text_width(const OPXUIRenderer* r, const char* text, int length, float fontSize) {
    float width = 0.0f;
    for (int i = 0; i < length; i++) width += glyph_for(r, (unsigned char)text[i])->xadvance;
    return width * (fontSize / FONT_BAKE_SIZE);
}

void opx_uirender_text(OPXUIRenderer* r, float x, float y, float fontSize, const char* text,
                       int length, float cr, float cg, float cb, float ca) {
    const float k        = fontSize / FONT_BAKE_SIZE;
    const float baseline = y + r->ascentRatio * fontSize;
    float cx = x;

    for (int i = 0; i < length; i++) {
        const stbtt_bakedchar* g = glyph_for(r, (unsigned char)text[i]);
        float gw = (float)(g->x1 - g->x0) * k;
        float gh = (float)(g->y1 - g->y0) * k;
        float gx = cx + g->xoff * k;
        float gy = baseline + g->yoff * k;
        push_quad(r, gx, gy, gx + gw, gy + gh,
                  g->x0 / r->atlasSize, g->y0 / r->atlasSize,
                  g->x1 / r->atlasSize, g->y1 / r->atlasSize, cr, cg, cb, ca);
        cx += g->xadvance * k;
    }
}

void opx_uirender_record(OPXUIRenderer* r, VkCommandBuffer cmd, VkExtent2D extent) {
    if (r->vertexCount == 0) return;

    VkViewport viewport = {0.0f, 0.0f, (float)extent.width, (float)extent.height, 0.0f, 1.0f};
    VkRect2D scissor = {{0, 0}, extent};
    float screen[2] = {r->screenWidth, r->screenHeight};
    VkDeviceSize offset = 0;

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipeline);
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipelineLayout, 0, 1,
                            &r->descriptorSet, 0, NULL);
    vkCmdPushConstants(cmd, r->pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(screen), screen);
    vkCmdBindVertexBuffers(cmd, 0, 1, &r->vertexBuffers[r->frame], &offset);
    vkCmdDraw(cmd, r->vertexCount, 1, 0, 0);
}
