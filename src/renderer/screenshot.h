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

// Records a copy of `image` (in PRESENT_SRC layout) into the buffer; it ends in PRESENT_SRC again
void opx_screenshot_record(const OPXScreenshot* shot, VkCommandBuffer cmd, VkImage image);

// After the GPU is idle: writes the buffer to `path` as a PNG. Returns false on failure.
bool opx_screenshot_save(const OPXScreenshot* shot, VkDevice device, const char* path);

#endif // OPXIUM_SCREENSHOT_H
