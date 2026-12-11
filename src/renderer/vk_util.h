#ifndef OPXIUM_VK_UTIL_H
#define OPXIUM_VK_UTIL_H

// Small Vulkan helpers shared by the engine's renderers. Internal: not part of the public API.

#include "opxium/types.h"
#include <stddef.h>

// Reads a whole file into memory (caller frees). Returns NULL and prints a message on failure.
void* opx_vk_read_file(const char* path, size_t* outSize);

bool opx_vk_find_memory_type(VkPhysicalDevice phys, uint32_t typeBits, VkMemoryPropertyFlags props,
                             uint32_t* outIndex);

bool opx_vk_create_buffer(VkDevice device, VkPhysicalDevice phys, VkDeviceSize size,
                          VkBufferUsageFlags usage, VkMemoryPropertyFlags props,
                          VkBuffer* buffer, VkDeviceMemory* memory);

VkShaderModule opx_vk_load_shader(VkDevice device, const char* path);

// Creates a sampled 2D image, uploads `pixels` (width * height * 4 bytes) and leaves it in
// SHADER_READ_ONLY layout. Blocks until the upload is done. On failure nothing is leaked.
bool opx_vk_create_image_rgba(VkDevice device, VkPhysicalDevice phys, VkQueue queue,
                              VkCommandPool pool, int width, int height, VkFormat format,
                              const unsigned char* pixels, VkImage* image, VkDeviceMemory* memory,
                              VkImageView* view);

#endif // OPXIUM_VK_UTIL_H
