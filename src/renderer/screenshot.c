#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../vendor/stb_image_write.h"

#include "screenshot.h"
#include "vk_util.h"
#include <stdio.h>
#include <stdlib.h>

bool opx_screenshot_create(OPXScreenshot* shot, VkDevice device, VkPhysicalDevice phys,
                           VkFormat format, VkExtent2D extent) {
    shot->buffer = VK_NULL_HANDLE;
    shot->memory = VK_NULL_HANDLE;
    shot->format = format;
    shot->width  = extent.width;
    shot->height = extent.height;
    shot->size   = (VkDeviceSize)extent.width * extent.height * 4;
    return opx_vk_create_buffer(device, phys, shot->size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                &shot->buffer, &shot->memory);
}

void opx_screenshot_destroy(OPXScreenshot* shot, VkDevice device) {
    if (shot->buffer) vkDestroyBuffer(device, shot->buffer, NULL);
    if (shot->memory) vkFreeMemory(device, shot->memory, NULL);
    shot->buffer = VK_NULL_HANDLE;
    shot->memory = VK_NULL_HANDLE;
}

void opx_screenshot_record(const OPXScreenshot* shot, VkCommandBuffer cmd, VkImage image) {
    VkImageMemoryBarrier barrier = {0};
    barrier.sType               = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image               = image;
    barrier.subresourceRange    = (VkImageSubresourceRange){VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

    barrier.oldLayout     = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    barrier.newLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, NULL, 0, NULL, 1, &barrier);

    VkBufferImageCopy copy = {0};
    copy.imageSubresource = (VkImageSubresourceLayers){VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent      = (VkExtent3D){shot->width, shot->height, 1};
    vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, shot->buffer, 1, &copy);

    barrier.oldLayout     = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.newLayout     = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    barrier.dstAccessMask = 0;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                         0, 0, NULL, 0, NULL, 1, &barrier);
}

bool opx_screenshot_save(const OPXScreenshot* shot, VkDevice device, const char* path) {
    unsigned char* src;
    if (vkMapMemory(device, shot->memory, 0, shot->size, 0, (void**)&src) != VK_SUCCESS) return false;

    unsigned char* rgba = malloc((size_t)shot->size);
    if (!rgba) { vkUnmapMemory(device, shot->memory); return false; }

    const bool bgr = shot->format == VK_FORMAT_B8G8R8A8_SRGB || shot->format == VK_FORMAT_B8G8R8A8_UNORM;
    for (size_t i = 0; i < (size_t)shot->size; i += 4) {
        rgba[i + 0] = bgr ? src[i + 2] : src[i + 0];
        rgba[i + 1] = src[i + 1];
        rgba[i + 2] = bgr ? src[i + 0] : src[i + 2];
        rgba[i + 3] = 255;
    }
    vkUnmapMemory(device, shot->memory);

    int ok = stbi_write_png(path, (int)shot->width, (int)shot->height, 4, rgba, (int)shot->width * 4);
    free(rgba);
    return ok != 0;
}
