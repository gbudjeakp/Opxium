#ifndef OPXIUM_SCREENSHOT_H
#define OPXIUM_SCREENSHOT_H

// Saves the finished frame to a PNG. Internal: driven by the OPXIUM_SCREENSHOT environment
// variable (see opxium_engine_init). Handy for smoke tests and documentation images.

#include "opxium/types.h"

typedef struct {
    VkBuffer       buffer;
    VkDeviceMemory memory;
    VkDeviceSize   size;
    VkFormat       format;
    uint32_t       width, height;
} OPXScreenshot;

// Allocates the readback buffer for an image of this size. False if it cannot be created.
bool opx_screenshot_create(OPXScreenshot* shot, VkDevice device, VkPhysicalDevice phys,
                           VkFormat format, VkExtent2D extent);
void opx_screenshot_destroy(OPXScreenshot* shot, VkDevice device);

// Records a copy of `image`, which was just drawn to and is in `layout`, into the buffer. It ends in
// the same layout.
void opx_screenshot_record(const OPXScreenshot* shot, VkCommandBuffer cmd, VkImage image, VkImageLayout layout);

// After the GPU is idle: writes the buffer to `path` as a PNG. Returns false on failure.
bool opx_screenshot_save(const OPXScreenshot* shot, VkDevice device, const char* path);
// The same, made smaller to at most `width` pixels across
bool opx_screenshot_save_small(const OPXScreenshot* shot, VkDevice device, const char* path, int width);

#endif // OPXIUM_SCREENSHOT_H
