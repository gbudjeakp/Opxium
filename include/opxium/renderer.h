#ifndef OPXIUM_RENDERER_H
#define OPXIUM_RENDERER_H

#include "types.h"
#include "swapchain.h"

struct OpxiumRenderer {
    VkRenderPass renderPass;
    VkFramebuffer* framebuffers;
    uint32_t framebufferCount;
    VkCommandPool commandPool;
};

// A pass that clears one colour image and draws into it. Passes made for the same format are
// compatible, so a pipeline made for one works in all of them.
bool opxium_render_pass_make(VkDevice device, VkFormat format, VkImageLayout before, VkImageLayout after, VkRenderPass* renderPass);

OpxiumResult opxium_renderer_create(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkSurfaceKHR surface,
    OpxiumSwapchain* swapchain,
    OpxiumRenderer* renderer
);

// Remakes the framebuffers after the swapchain was replaced. The device must be idle.
OpxiumResult opxium_renderer_resize(VkDevice device, OpxiumSwapchain* swapchain, OpxiumRenderer* renderer);
void opxium_renderer_destroy(VkDevice device, OpxiumRenderer* renderer);

#endif // OPXIUM_RENDERER_H
