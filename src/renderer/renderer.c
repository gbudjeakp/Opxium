#include "opxium/renderer.h"
#include "opxium/device.h"
#include <stdio.h>
#include <stdlib.h>

bool opxium_render_pass_make(VkDevice device, VkFormat imageFormat, VkImageLayout before, VkImageLayout after, VkRenderPass* renderPass) {
    VkAttachmentDescription colorAttachment = {0};
    colorAttachment.format         = imageFormat;
    colorAttachment.samples        = VK_SAMPLE_COUNT_1_BIT;
    colorAttachment.loadOp         = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachment.storeOp        = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachment.stencilLoadOp  = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colorAttachment.initialLayout  = before;
    colorAttachment.finalLayout    = after;

    VkAttachmentReference colorAttachmentRef = {0};
    colorAttachmentRef.attachment = 0;
    colorAttachmentRef.layout     = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass = {0};
    subpass.pipelineBindPoint    = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments    = &colorAttachmentRef;

    // Wait for swapchain image to be ready before writing color
    VkSubpassDependency dependency = {0};
    dependency.srcSubpass    = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass    = 0;
    dependency.srcStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstStageMask  = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo renderPassInfo = {0};
    renderPassInfo.sType           = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 1;
    renderPassInfo.pAttachments    = &colorAttachment;
    renderPassInfo.subpassCount    = 1;
    renderPassInfo.pSubpasses      = &subpass;
    renderPassInfo.dependencyCount = 1;
    renderPassInfo.pDependencies   = &dependency;

    if (vkCreateRenderPass(device, &renderPassInfo, NULL, renderPass) != VK_SUCCESS) {
        fprintf(stderr, "[Opxium] Failed to create render pass\n");
        return false;
    }
    return true;
}

static OpxiumResult create_framebuffers(VkDevice device, VkRenderPass renderPass,
                                         OpxiumSwapchain* swapchain,
                                         VkFramebuffer** framebuffers) {
    *framebuffers = malloc(swapchain->imageCount * sizeof(VkFramebuffer));
    if (!*framebuffers) return OPXIUM_ERROR_OUT_OF_MEMORY;

    for (uint32_t i = 0; i < swapchain->imageCount; i++) {
        VkImageView attachments[] = {swapchain->imageViews[i]};

        VkFramebufferCreateInfo fbInfo = {0};
        fbInfo.sType           = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass      = renderPass;
        fbInfo.attachmentCount = 1;
        fbInfo.pAttachments    = attachments;
        fbInfo.width           = swapchain->extent.width;
        fbInfo.height          = swapchain->extent.height;
        fbInfo.layers          = 1;

        if (vkCreateFramebuffer(device, &fbInfo, NULL, &(*framebuffers)[i]) != VK_SUCCESS) {
            fprintf(stderr, "[Opxium] Failed to create framebuffer %u\n", i);
            for (uint32_t j = 0; j < i; j++)
                vkDestroyFramebuffer(device, (*framebuffers)[j], NULL);
            free(*framebuffers);
            *framebuffers = NULL;
            return OPXIUM_ERROR_VULKAN_FAILED;
        }
    }
    return OPXIUM_SUCCESS;
}

static void destroy_framebuffers(VkDevice device, OpxiumRenderer* renderer) {
    for (uint32_t i = 0; renderer->framebuffers && i < renderer->framebufferCount; i++)
        vkDestroyFramebuffer(device, renderer->framebuffers[i], NULL);
    free(renderer->framebuffers);
    renderer->framebuffers = NULL;
    renderer->framebufferCount = 0;
}

OpxiumResult opxium_renderer_resize(VkDevice device, OpxiumSwapchain* swapchain, OpxiumRenderer* renderer) {
    destroy_framebuffers(device, renderer);
    OpxiumResult result = create_framebuffers(device, renderer->renderPass, swapchain, &renderer->framebuffers);
    if (result == OPXIUM_SUCCESS) renderer->framebufferCount = swapchain->imageCount;
    return result;
}

OpxiumResult opxium_renderer_create(VkDevice device, VkPhysicalDevice physicalDevice,
                                     VkSurfaceKHR surface, OpxiumSwapchain* swapchain,
                                     OpxiumRenderer* renderer) {
    OpxiumResult result;

    if (!opxium_render_pass_make(device, swapchain->imageFormat, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                                 &renderer->renderPass))
        return OPXIUM_ERROR_VULKAN_FAILED;
    printf("[Opxium] Render pass created\n");

    result = create_framebuffers(device, renderer->renderPass, swapchain, &renderer->framebuffers);
    if (result != OPXIUM_SUCCESS) {
        vkDestroyRenderPass(device, renderer->renderPass, NULL);
        return result;
    }
    renderer->framebufferCount = swapchain->imageCount;

    QueueFamilyIndices indices = opxium_find_queue_families(physicalDevice, surface);

    VkCommandPoolCreateInfo poolInfo = {0};
    poolInfo.sType            = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags            = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = (uint32_t)indices.graphicsFamily;

    if (vkCreateCommandPool(device, &poolInfo, NULL, &renderer->commandPool) != VK_SUCCESS) {
        fprintf(stderr, "[Opxium] Failed to create command pool\n");
        destroy_framebuffers(device, renderer);
        vkDestroyRenderPass(device, renderer->renderPass, NULL);
        return OPXIUM_ERROR_VULKAN_FAILED;
    }

    printf("[Opxium] Command pool created\n");
    return OPXIUM_SUCCESS;
}

void opxium_renderer_destroy(VkDevice device, OpxiumRenderer* renderer) {
    if (renderer->commandPool != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device, renderer->commandPool, NULL);
        renderer->commandPool = VK_NULL_HANDLE;
    }
    destroy_framebuffers(device, renderer);
    if (renderer->renderPass != VK_NULL_HANDLE) {
        vkDestroyRenderPass(device, renderer->renderPass, NULL);
        renderer->renderPass = VK_NULL_HANDLE;
    }
}
