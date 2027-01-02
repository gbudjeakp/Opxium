#include "opxium/ui_renderer.h"
#include "vk_util.h"
#include "opxium/richtext.h"
#include "../ui/text_order.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ATLAS_SIZE 2048
#define LETTERS    UINT32_MAX   // the texture of a batch that shows text

// What shaders/ui.frag does with a vertex
enum { KIND_TEXT, KIND_SOLID, KIND_PICTURE, KIND_BORDER };

static float srgb_to_linear(float c255) {
    float c = c255 / 255.0f;
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

// ── The picture of the letters ────────────────────────────────────────────────

static bool create_atlas(OPXUIRenderer* r, VkPhysicalDevice phys, const char* fontPath) {
    size_t size = 0;
    unsigned char* ttf = opx_vk_read_file(fontPath, &size);
    if (!ttf || !opx_fonts_init(&r->fonts, ATLAS_SIZE)) { free(ttf); return false; }
    if (opx_fonts_add(&r->fonts, ttf, size) < 0) {
        fprintf(stderr, "[Opxium UI] %s is not a font\n", fontPath);
        return false;
    }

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
    if (vkCreateImage(r->device, &imgInfo, NULL, &r->atlasImage) != VK_SUCCESS) return false;

    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(r->device, r->atlasImage, &req);
    VkMemoryAllocateInfo alloc = {0};
    alloc.sType          = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    if (!opx_vk_find_memory_type(phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &alloc.memoryTypeIndex) ||
        vkAllocateMemory(r->device, &alloc, NULL, &r->atlasMemory) != VK_SUCCESS)
        return false;
    vkBindImageMemory(r->device, r->atlasImage, r->atlasMemory, 0);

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

void opx_uirender_upload(OPXUIRenderer* r, VkCommandBuffer cmd) {
    OPXFonts* f = &r->fonts;
    if (f->dirtyBottom <= f->dirtyTop) return;
    const size_t row = (size_t)f->atlasSize, start = (size_t)f->dirtyTop * row;
    memcpy((uint8_t*)r->uploadMapped[r->frame] + start, f->pixels + start, (size_t)(f->dirtyBottom - f->dirtyTop) * row);

    // The frame before this one may still be reading: the barrier waits for it
    VkImageMemoryBarrier barrier = {0};
    barrier.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image               = r->atlasImage;
    barrier.subresourceRange    = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.oldLayout     = r->atlasReady ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);

    VkBufferImageCopy copy = {0};
    copy.bufferOffset     = start;
    copy.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageOffset      = (VkOffset3D){0, f->dirtyTop, 0};
    copy.imageExtent      = (VkExtent3D){(uint32_t)f->atlasSize, (uint32_t)(f->dirtyBottom - f->dirtyTop), 1};
    vkCmdCopyBufferToImage(cmd, r->uploadBuffers[r->frame], r->atlasImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);

    barrier.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout     = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);
    r->atlasReady = true;
    f->dirtyTop = f->dirtyBottom = 0;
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

    VkVertexInputBindingDescription bindingDesc = {0, sizeof(OPXUIVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[7] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT,       offsetof(OPXUIVertex, pos)},
        {1, 0, VK_FORMAT_R32G32_SFLOAT,       offsetof(OPXUIVertex, uv)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(OPXUIVertex, color)},
        {3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(OPXUIVertex, box)},
        {4, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(OPXUIVertex, radii)},
        {5, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(OPXUIVertex, extra)},
        {6, 0, VK_FORMAT_R32_SFLOAT,          offsetof(OPXUIVertex, kind)},
    };
    VkPipelineVertexInputStateCreateInfo vertexInput = {0};
    vertexInput.sType                           = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInput.vertexBindingDescriptionCount   = 1;
    vertexInput.pVertexBindingDescriptions      = &bindingDesc;
    vertexInput.vertexAttributeDescriptionCount = 7;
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

static bool create_mapped(OPXUIRenderer* r, VkPhysicalDevice phys, VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer* buffer,
                          VkDeviceMemory* memory, void** mapped) {
    return opx_vk_create_buffer(r->device, phys, size, usage,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, buffer, memory) &&
           vkMapMemory(r->device, *memory, 0, size, 0, mapped) == VK_SUCCESS;
}

OpxiumResult opx_uirender_create(OPXUIRenderer* r, VkDevice device, VkPhysicalDevice physicalDevice,
                                 VkRenderPass renderPass, VkFormat swapchainFormat, const char* vertSpvPath,
                                 const char* fragSpvPath, const char* fontPath, const OPXSpriteRenderer* sprites) {
    memset(r, 0, sizeof(*r));
    r->device     = device;
    r->sprites    = sprites;
    r->pixelScale = 1;
    r->srgbTarget = swapchainFormat == VK_FORMAT_B8G8R8A8_SRGB ||
                    swapchainFormat == VK_FORMAT_R8G8B8A8_SRGB;

    bool ok = create_atlas(r, physicalDevice, fontPath) && create_pipeline(r, renderPass, vertSpvPath, fragSpvPath);
    for (int i = 0; ok && i < OPX_UI_FRAMES_IN_FLIGHT; i++)
        ok = create_mapped(r, physicalDevice, sizeof(OPXUIVertex) * OPX_UI_MAX_VERTICES, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                           &r->vertexBuffers[i], &r->vertexMemory[i], (void**)&r->mapped[i]) &&
             create_mapped(r, physicalDevice, ATLAS_SIZE * ATLAS_SIZE, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                           &r->uploadBuffers[i], &r->uploadMemory[i], &r->uploadMapped[i]);
    if (!ok) {
        opx_uirender_destroy(r);
        return OPXIUM_ERROR_VULKAN_FAILED;
    }

    printf("[Opxium UI] Renderer created\n");
    return OPXIUM_SUCCESS;
}

void opx_uirender_destroy(OPXUIRenderer* r) {
    if (!r->device) return;
    for (int i = 0; i < OPX_UI_FRAMES_IN_FLIGHT; i++) {
        if (r->vertexBuffers[i]) vkDestroyBuffer(r->device, r->vertexBuffers[i], NULL);
        if (r->vertexMemory[i]) vkFreeMemory(r->device, r->vertexMemory[i], NULL);   // unmaps it too
        if (r->uploadBuffers[i]) vkDestroyBuffer(r->device, r->uploadBuffers[i], NULL);
        if (r->uploadMemory[i]) vkFreeMemory(r->device, r->uploadMemory[i], NULL);
    }
    if (r->pipeline) vkDestroyPipeline(r->device, r->pipeline, NULL);
    if (r->pipelineLayout) vkDestroyPipelineLayout(r->device, r->pipelineLayout, NULL);
    if (r->descriptorPool) vkDestroyDescriptorPool(r->device, r->descriptorPool, NULL);
    if (r->descriptorLayout) vkDestroyDescriptorSetLayout(r->device, r->descriptorLayout, NULL);
    if (r->sampler) vkDestroySampler(r->device, r->sampler, NULL);
    if (r->atlasView) vkDestroyImageView(r->device, r->atlasView, NULL);
    if (r->atlasImage) vkDestroyImage(r->device, r->atlasImage, NULL);
    if (r->atlasMemory) vkFreeMemory(r->device, r->atlasMemory, NULL);
    opx_fonts_destroy(&r->fonts);
    memset(r, 0, sizeof(*r));
}

// ── Batching ──────────────────────────────────────────────────────────────────

void opx_uirender_begin(OPXUIRenderer* r, uint32_t frameIndex, float screenWidth, float screenHeight, float pixelScale) {
    r->frame        = frameIndex % OPX_UI_FRAMES_IN_FLIGHT;
    r->vertexCount  = 0;
    r->batchCount   = 0;
    r->screenWidth  = screenWidth;
    r->screenHeight = screenHeight;
    r->pixelScale   = pixelScale > 0 ? pixelScale : 1;
    r->clips[0]     = (OPXRect){0, 0, screenWidth, screenHeight};
    r->clipCount    = 1;
    opx_fonts_frame(&r->fonts);
}

void opx_uirender_clip_push(OPXUIRenderer* r, OPXRect box) {
    // Deeper than there is room for: count it, so the pops still match, but keep the last clip
    if (r->clipCount >= OPX_UI_MAX_CLIPS) { r->clipCount++; return; }
    OPXRect c = r->clips[r->clipCount - 1];
    float x0 = fmaxf(c.x, box.x), y0 = fmaxf(c.y, box.y);
    float x1 = fminf(c.x + c.w, box.x + box.w), y1 = fminf(c.y + c.h, box.y + box.h);
    r->clips[r->clipCount++] = (OPXRect){x0, y0, fmaxf(x1 - x0, 0), fmaxf(y1 - y0, 0)};
}

void opx_uirender_clip_pop(OPXUIRenderer* r) {
    if (r->clipCount > 1) r->clipCount--;
}

static const OPXRect* current_clip(const OPXUIRenderer* r) {
    return &r->clips[(r->clipCount < OPX_UI_MAX_CLIPS ? r->clipCount : OPX_UI_MAX_CLIPS) - 1];
}

// A place for six vertices that use this texture. Solid shapes use none and go with any.
static OPXUIVertex* reserve(OPXUIRenderer* r, uint32_t texture, bool any) {
    const OPXRect* clip = current_clip(r);
    if (clip->w <= 0 || clip->h <= 0 || r->vertexCount + 6 > OPX_UI_MAX_VERTICES) return NULL;
    OPXUIBatch* b = r->batchCount ? &r->batches[r->batchCount - 1] : NULL;
    if (!b || b->shader || (b->texture != texture && !any) || memcmp(&b->clip, clip, sizeof(*clip)) != 0) {
        if (r->batchCount == OPX_UI_MAX_BATCHES) return NULL;
        b = &r->batches[r->batchCount++];
        *b = (OPXUIBatch){.texture = texture, .clip = *clip, .first = r->vertexCount};
    }
    OPXUIVertex* v = &r->mapped[r->frame][r->vertexCount];
    b->count += 6;
    r->vertexCount += 6;
    return v;
}

static void to_target(const OPXUIRenderer* r, const float color[4], float out[4]) {
    for (int i = 0; i < 3; i++) out[i] = r->srgbTarget ? srgb_to_linear(color[i]) : color[i] / 255.0f;
    out[3] = color[3] / 255.0f;
}

// `part` is the piece being drawn of the shape `whole`, which the rounded corners belong to
static void push_quad(OPXUIRenderer* r, uint32_t texture, int kind, OPXRect part, OPXRect uv, OPXRect whole, const float radii[4],
                      const float color[4], const float extra[4]) {
    if (part.w <= 0 || part.h <= 0) return;
    OPXUIVertex* v = reserve(r, texture, kind == KIND_SOLID || kind == KIND_BORDER);
    if (!v) return;
    OPXUIVertex base = {.box = {0, 0, whole.w * 0.5f, whole.h * 0.5f}, .kind = (float)kind};
    to_target(r, color, base.color);
    if (extra) memcpy(base.extra, extra, sizeof(base.extra));
    float most = fminf(whole.w, whole.h) * 0.5f;
    for (int i = 0; radii && i < 4; i++) base.radii[i] = fminf(fmaxf(radii[i], 0), most);
    static const float CORNERS[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
    for (int i = 0; i < 6; i++) {
        float cx = CORNERS[i][0], cy = CORNERS[i][1];
        v[i] = base;
        v[i].pos[0] = part.x + part.w * cx;
        v[i].pos[1] = part.y + part.h * cy;
        v[i].uv[0]  = uv.x + uv.w * cx;
        v[i].uv[1]  = uv.y + uv.h * cy;
        v[i].box[0] = v[i].pos[0] - (whole.x + whole.w * 0.5f);
        v[i].box[1] = v[i].pos[1] - (whole.y + whole.h * 0.5f);
    }
}

void opx_uirender_box(OPXUIRenderer* r, OPXRect box, const float radii[4], const float color[4]) {
    push_quad(r, LETTERS, KIND_SOLID, box, (OPXRect){0}, box, radii, color, NULL);
}

void opx_uirender_rect(OPXUIRenderer* r, float x, float y, float w, float h, float cr, float cg, float cb, float ca) {
    opx_uirender_box(r, (OPXRect){x, y, w, h}, NULL, (float[4]){cr, cg, cb, ca});
}

void opx_uirender_border(OPXUIRenderer* r, OPXRect box, const float radii[4], const float widths[4], const float color[4]) {
    push_quad(r, LETTERS, KIND_BORDER, box, (OPXRect){0}, box, radii, color, widths);
}

// A picture with a shader is one sprite, drawn with the sprite renderer's own pipeline. It is kept in the
// vertex buffer with the rest: one vertex has room for it.
_Static_assert(sizeof(OPXUIVertex) >= sizeof(OPXSpriteInstance), "a sprite has to fit in a vertex");

static void push_shaded(OPXUIRenderer* r, const OPXUIPicture* p, OPXRect box, OPXRect frame, OPXRect kept, int iw, int ih, const float tint[4]) {
    if (p->shader.id >= OPX_MAX_SHADERS || r->vertexCount + 1 > OPX_UI_MAX_VERTICES || r->batchCount == OPX_UI_MAX_BATCHES) return;
    OPXSpriteInstance s = {
        .pos = {box.x, box.y}, .size = {box.w, box.h}, .flip = p->flipX ? 1.0f : 0.0f,
        .rect = {frame.x / (float)iw, frame.y / (float)ih, (frame.x + frame.w) / (float)iw, (frame.y + frame.h) / (float)ih},
        .kept = {kept.x / (float)iw, kept.y / (float)ih, (kept.x + kept.w) / (float)iw, (kept.y + kept.h) / (float)ih},
    };
    to_target(r, tint, s.color);
    OPXUIBatch* b = &r->batches[r->batchCount++];
    *b = (OPXUIBatch){.texture = p->texture.id, .clip = *current_clip(r), .first = r->vertexCount, .count = 1, .shader = p->shader.id};
    memcpy(b->params, p->params, sizeof(b->params));
    memcpy(&r->mapped[r->frame][r->vertexCount++], &s, sizeof(s));
}

void opx_uirender_picture(OPXUIRenderer* r, const OPXUIPicture* p, OPXRect box, const float radii[4],
                          const float over[4]) {
    int w, h;
    OPXRect place;
    OPXRect from, kept;   // where the pixels are; they differ for a trimmed frame
    int iw, ih;   // the image it is in: its atlas page, or itself
    if (!r->sprites || !opx_texture_size(r->sprites, p->texture, &w, &h) ||
        !opx_texture_place(r->sprites, p->texture, &place, &iw, &ih)) return;
    OPXRect src = p->src.w > 0 && p->src.h > 0 ? p->src : (OPXRect){0, 0, (float)w, (float)h};
    opx_texture_part(r->sprites, p->texture, src, &from, &kept);
    if (kept.w <= 0 || kept.h <= 0) return;
    float extra[4] = {0}, tint[4] = {255, 255, 255, 255};
    const uint8_t* t = p->tint;
    if (t[0] || t[1] || t[2] || t[3]) for (int i = 0; i < 4; i++) tint[i] = t[i];
    if (p->shader.id != 0) {
        push_shaded(r, p, box, (OPXRect){place.x + from.x, place.y + from.y, src.w, src.h}, (OPXRect){place.x + kept.x, place.y + kept.y, kept.w, kept.h}, iw, ih, tint);
        return;
    }
    if (over) to_target(r, over, extra);

    // Cut in three both ways: edge, middle, edge. Without a slice the middle is everything.
    float cut  = fminf(fmaxf(p->slice, 0), fminf(src.w, src.h) * 0.5f);
    float edge = fminf(cut * (p->scale > 0 ? p->scale : 1), fminf(box.w, box.h) * 0.5f);
    const float sx[4] = {0, cut, src.w - cut, src.w}, sy[4] = {0, cut, src.h - cut, src.h};
    const float dx[4] = {0, edge, box.w - edge, box.w}, dy[4] = {0, edge, box.h - edge, box.h};
    for (int j = 0; j < 3; j++) {
        for (int i = 0; i < 3; i++) {
            OPXRect part = {box.x + dx[i], box.y + dy[j], dx[i + 1] - dx[i], dy[j + 1] - dy[j]};
            // Only as much of it as there are pixels for
            const float cutW = sx[i + 1] - sx[i], cutH = sy[j + 1] - sy[j];
            const float u0 = fmaxf(from.x + sx[i], kept.x), u1 = fminf(from.x + sx[i + 1], kept.x + kept.w);
            const float v0 = fmaxf(from.y + sy[j], kept.y), v1 = fminf(from.y + sy[j + 1], kept.y + kept.h);
            if (u1 <= u0 || v1 <= v0) continue;
            part.x += (u0 - from.x - sx[i]) * part.w / cutW;
            part.y += (v0 - from.y - sy[j]) * part.h / cutH;
            part.w *= (u1 - u0) / cutW;
            part.h *= (v1 - v0) / cutH;
            OPXRect uv = {(place.x + u0) / (float)iw, (place.y + v0) / (float)ih, (u1 - u0) / (float)iw, (v1 - v0) / (float)ih};
            if (p->flipX) {
                part.x = box.x * 2.0f + box.w - part.x - part.w;
                uv.x += uv.w;
                uv.w = -uv.w;
            }
            push_quad(r, p->texture.id, KIND_PICTURE, part, uv, box, radii, tint, extra);
        }
    }
}

void opx_uirender_text_font(OPXUIRenderer* r, int font, float x, float y, float fontSize, float spacing, const char* text, int length,
                       const float color[4]) {
    OPXFonts* f = &r->fonts;
    if (f->count == 0) return;
    if (font < 0 || font >= f->count) font = 0;
    // Drawn at the size it has on the screen and put on whole pixels, so that small text is sharp
    const int size     = (int)fminf(fmaxf(roundf(fontSize * r->pixelScale), 1), OPX_FONT_SIZE_MAX);
    const float k      = fontSize / (float)size, s = r->pixelScale, atlas = (float)f->atlasSize;
    const float base   = roundf((y + f->fonts[font].ascent * fontSize) * s) / s;
    const char* end    = text + length;
    uint32_t codes[OPX_TEXT_LINE_MAX];
    const bool order = opx_text_needs_order(text, length);
    const int count  = order ? opx_text_visual(text, length, codes, OPX_TEXT_LINE_MAX) : 0;
    OPXRect last = {x, base, 0, 0};   // the letter before, for the accents that stand on it
    for (int i = 0; order ? i < count : text < end; i++) {
        const uint32_t code = order ? codes[i] : opx_utf8_next(&text, end);
        const OPXGlyph* g = opx_fonts_glyph(f, font, code, size);
        if (!g) continue;
        OPXRect box = {roundf((x + g->left * k) * s) / s, base + g->top * k, (float)g->w * k, (float)g->h * k};
        if (opx_text_is_mark(code)) {
            if (last.w <= 0 || box.w <= 0) continue;
            box.x = roundf((last.x + (last.w - box.w) * 0.5f) * s) / s;
            const float gap = fontSize * 0.04f;
            if (box.y + box.h < base - fontSize * 0.2f) {   // above: clear of a tall letter, and of another accent
                if (box.y + box.h > last.y - gap) box.y = last.y - gap - box.h;
                last.y = box.y;
                last.h += gap + box.h;
            }
            push_quad(r, LETTERS, KIND_TEXT, box, (OPXRect){(float)g->x / atlas, (float)g->y / atlas, (float)g->w / atlas, (float)g->h / atlas},
                      box, NULL, color, NULL);
            continue;
        }
        last = box;
        push_quad(r, LETTERS, KIND_TEXT, box, (OPXRect){(float)g->x / atlas, (float)g->y / atlas, (float)g->w / atlas, (float)g->h / atlas},
                  box, NULL, color, NULL);
        x += g->advance * fontSize + spacing;
    }
}

void opx_uirender_text(OPXUIRenderer* r, float x, float y, float fontSize, const char* text, int length, float cr, float cg, float cb,
                       float ca) {
    opx_uirender_text_font(r, 0, x, y, fontSize, 0, text, length, (float[4]){cr, cg, cb, ca});
}

float opx_uirender_text_width(const OPXUIRenderer* r, const char* text, int length, float fontSize) {
    return opx_fonts_width(&r->fonts, 0, text, length, fontSize, 0);
}

static VkDescriptorSet set_of(const OPXUIRenderer* r, uint32_t texture) {
    // Made by the sprite renderer for a layout that is the same as ours, so it fits here too
    if (texture < OPX_MAX_TEXTURES && r->sprites && r->sprites->textures[texture].used) return r->sprites->textures[texture].set;
    return r->descriptorSet;
}

void opx_uirender_record(OPXUIRenderer* r, VkCommandBuffer cmd, VkExtent2D extent) {
    if (r->vertexCount == 0 || !r->atlasReady) return;

    VkViewport viewport = {0.0f, 0.0f, (float)extent.width, (float)extent.height, 0.0f, 1.0f};
    float screen[2] = {r->screenWidth, r->screenHeight};
    float sx = (float)extent.width / r->screenWidth, sy = (float)extent.height / r->screenHeight;
    VkDeviceSize offset = 0;

    vkCmdSetViewport(cmd, 0, 1, &viewport);
    bool ours = false;   // our own pipeline is the one in use
    for (uint32_t i = 0; i < r->batchCount; i++) {
        const OPXUIBatch* b = &r->batches[i];
        int x0 = (int)fmaxf(floorf(b->clip.x * sx), 0), y0 = (int)fmaxf(floorf(b->clip.y * sy), 0);
        int x1 = (int)fminf(ceilf((b->clip.x + b->clip.w) * sx), (float)extent.width);
        int y1 = (int)fminf(ceilf((b->clip.y + b->clip.h) * sy), (float)extent.height);
        if (x1 <= x0 || y1 <= y0) continue;
        VkRect2D scissor = {{x0, y0}, {(uint32_t)(x1 - x0), (uint32_t)(y1 - y0)}};
        VkDescriptorSet set = set_of(r, b->texture);
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        if (b->shader) {
            const VkDeviceSize at = b->first * sizeof(OPXUIVertex);
            opx_sprites_record_one(r->sprites, cmd, r->vertexBuffers[r->frame], at, b->shader, set, screen, b->params);
            ours = false;
            continue;
        }
        if (!ours) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipeline);
            vkCmdPushConstants(cmd, r->pipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(screen), screen);
            vkCmdBindVertexBuffers(cmd, 0, 1, &r->vertexBuffers[r->frame], &offset);
            ours = true;
        }
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipelineLayout, 0, 1, &set, 0, NULL);
        vkCmdDraw(cmd, b->count, 1, b->first, 0);
    }
}
