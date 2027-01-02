#include "opxium/device.h"
#include "opxium/instance.h"
#include "opxium/swapchain.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

const char* const DEVICE_EXTENSIONS[] = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME
};
const uint32_t DEVICE_EXTENSION_COUNT = 1;

QueueFamilyIndices opxium_find_queue_families(VkPhysicalDevice device, VkSurfaceKHR surface) {
    QueueFamilyIndices indices = {0};
    indices.graphicsFamily = -1;
    indices.presentFamily = -1;
    indices.graphicsFamilyHasValue = false;
    indices.presentFamilyHasValue = false;

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, NULL);

    VkQueueFamilyProperties* queueFamilies = malloc(queueFamilyCount * sizeof(VkQueueFamilyProperties));
    if (!queueFamilies) {
        return indices;
    }
    vkGetPhysicalDeviceQueueFamilyProperties(device, &queueFamilyCount, queueFamilies);

    for (uint32_t i = 0; i < queueFamilyCount; i++) {
        // Check for graphics support
        if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            indices.graphicsFamily = i;
            indices.graphicsFamilyHasValue = true;
        }

        // Check for present support
        VkBool32 presentSupport = false;
        vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &presentSupport);
        if (presentSupport) {
            indices.presentFamily = i;
            indices.presentFamilyHasValue = true;
        }

        // Found both, we're done
        if (indices.graphicsFamilyHasValue && indices.presentFamilyHasValue) {
            break;
        }
    }

    free(queueFamilies);
    return indices;
}

bool opxium_check_device_extension_support(VkPhysicalDevice device) {
    uint32_t extensionCount;
    vkEnumerateDeviceExtensionProperties(device, NULL, &extensionCount, NULL);

    VkExtensionProperties* availableExtensions = malloc(extensionCount * sizeof(VkExtensionProperties));
    if (!availableExtensions) {
        return false;
    }
    vkEnumerateDeviceExtensionProperties(device, NULL, &extensionCount, availableExtensions);

    // Check all required extensions are available
    for (uint32_t i = 0; i < DEVICE_EXTENSION_COUNT; i++) {
        bool found = false;
        for (uint32_t j = 0; j < extensionCount; j++) {
            if (strcmp(DEVICE_EXTENSIONS[i], availableExtensions[j].extensionName) == 0) {
                found = true;
                break;
            }
        }
        if (!found) {
            free(availableExtensions);
            return false;
        }
    }

    free(availableExtensions);
    return true;
}

bool opxium_is_device_suitable(VkPhysicalDevice device, VkSurfaceKHR surface) {
    VkPhysicalDeviceProperties deviceProperties;
    VkPhysicalDeviceFeatures deviceFeatures;
    vkGetPhysicalDeviceProperties(device, &deviceProperties);
    vkGetPhysicalDeviceFeatures(device, &deviceFeatures);

    printf("[Opxium] Checking GPU: %s\n", deviceProperties.deviceName);

    // Check queue families
    QueueFamilyIndices indices = opxium_find_queue_families(device, surface);
    bool queuesComplete = indices.graphicsFamilyHasValue && indices.presentFamilyHasValue;

    // Check device extensions
    bool extensionsSupported = opxium_check_device_extension_support(device);

    // Check swapchain support
    bool swapChainAdequate = false;
    if (extensionsSupported) {
        SwapChainSupportDetails swapChainSupport = opxium_query_swapchain_support(device, surface);
        swapChainAdequate = swapChainSupport.formatCount > 0 && swapChainSupport.presentModeCount > 0;
        opxium_free_swapchain_support_details(&swapChainSupport);
    }

    return queuesComplete && extensionsSupported && swapChainAdequate;
}

// How much a kind of device is wanted: a graphics card first, then the GPU built into the
// processor, then a virtual one, and last drawing on the processor itself (Mesa's lavapipe or
// SwiftShader), which works anywhere but slowly.
static int device_rank(VkPhysicalDeviceType type) {
    switch (type) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   return 4;
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 3;
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    return 2;
        case VK_PHYSICAL_DEVICE_TYPE_CPU:            return 1;
        default:                                     return 0;
    }
}

static const char* device_kind(VkPhysicalDeviceType type) {
    switch (type) {
        case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   return "graphics card";
        case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return "built-in GPU";
        case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    return "virtual GPU";
        case VK_PHYSICAL_DEVICE_TYPE_CPU:            return "processor (no GPU)";
        default:                                     return "device";
    }
}

static bool contains_ignoring_case(const char* text, const char* part) {
    size_t n = strlen(part);
    for (; *text; text++) {
        size_t k = 0;
        while (k < n && text[k] && tolower((unsigned char)text[k]) == tolower((unsigned char)part[k])) k++;
        if (k == n) return true;
    }
    return false;
}

// OPXIUM_GPU chooses instead of the ranking: "cpu" draws on the processor (to see how a game runs
// on a computer without a GPU), "integrated" or "discrete" picks that kind (integrated saves a
// laptop's battery), and anything else picks the first device whose name contains it ("nvidia").
static int wanted_rank(const VkPhysicalDeviceProperties* props, const char* want) {
    int rank = device_rank(props->deviceType);
    if (!want || !*want) return rank;
    bool match = (strcmp(want, "cpu") == 0 && props->deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) ||
                 (strcmp(want, "integrated") == 0 && props->deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) ||
                 (strcmp(want, "discrete") == 0 && props->deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) ||
                 contains_ignoring_case(props->deviceName, want);
    return match ? rank + 10 : rank;
}

static void say_how_to_run_without_gpu(void) {
#ifdef __APPLE__
    fprintf(stderr, "[Opxium] Every Mac that runs macOS 11 or later can draw with Metal; check that MoltenVK is installed (`make deps`)\n");
#else
    fprintf(stderr, "[Opxium] To run without a GPU, install a Vulkan driver that draws on the processor:\n"
                    "         sudo apt install mesa-vulkan-drivers   (Debian, Ubuntu)   or   sudo dnf install mesa-vulkan-drivers\n");
#endif
}

OpxiumResult opxium_pick_physical_device(VkInstance instance, VkSurfaceKHR surface, VkPhysicalDevice* physicalDevice) {
    *physicalDevice = VK_NULL_HANDLE;

    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(instance, &deviceCount, NULL);
    if (deviceCount == 0) {
        fprintf(stderr, "[Opxium] No GPU or other Vulkan device found\n");
        say_how_to_run_without_gpu();
        return OPXIUM_ERROR_DEVICE_NOT_FOUND;
    }

    VkPhysicalDevice* devices = malloc(deviceCount * sizeof(VkPhysicalDevice));
    if (!devices) return OPXIUM_ERROR_OUT_OF_MEMORY;
    vkEnumeratePhysicalDevices(instance, &deviceCount, devices);

    const char* want = getenv("OPXIUM_GPU");
    int bestRank = -1;
    VkPhysicalDeviceProperties best = {0};
    for (uint32_t i = 0; i < deviceCount; i++) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(devices[i], &props);
        int rank = wanted_rank(&props, want);
        if (rank > bestRank && opxium_is_device_suitable(devices[i], surface)) {
            bestRank = rank;
            best = props;
            *physicalDevice = devices[i];
        }
    }
    free(devices);

    if (*physicalDevice == VK_NULL_HANDLE) {
        fprintf(stderr, "[Opxium] No device found that can draw to a window\n");
        say_how_to_run_without_gpu();
        return OPXIUM_ERROR_DEVICE_NOT_FOUND;
    }
    if (want && *want && bestRank < 10)
        fprintf(stderr, "[Opxium] OPXIUM_GPU=%s matches no device; using the best one instead\n", want);
    printf("[Opxium] Drawing with %s: %s\n", device_kind(best.deviceType), best.deviceName);
    if (best.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU)
        printf("[Opxium] There is no GPU, so the processor draws every frame. Games work, more slowly: "
               "keep the window small, and draw fewer sprites at once\n");
    return OPXIUM_SUCCESS;
}

OpxiumResult opxium_create_logical_device(
    VkPhysicalDevice physicalDevice,
    VkSurfaceKHR surface,
    VkDevice* device,
    VkQueue* graphicsQueue,
    VkQueue* presentQueue,
    bool enableValidation
) {
    QueueFamilyIndices indices = opxium_find_queue_families(physicalDevice, surface);

    // Determine unique queue families
    uint32_t uniqueQueueFamilies[2];
    uint32_t queueFamilyCount = 0;

    uniqueQueueFamilies[queueFamilyCount++] = indices.graphicsFamily;
    if (indices.graphicsFamily != indices.presentFamily) {
        uniqueQueueFamilies[queueFamilyCount++] = indices.presentFamily;
    }

    VkDeviceQueueCreateInfo* queueCreateInfos = malloc(queueFamilyCount * sizeof(VkDeviceQueueCreateInfo));
    if (!queueCreateInfos) {
        return OPXIUM_ERROR_OUT_OF_MEMORY;
    }

    float queuePriority = 1.0f;
    for (uint32_t i = 0; i < queueFamilyCount; i++) {
        VkDeviceQueueCreateInfo queueCreateInfo = {0};
        queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueCreateInfo.queueFamilyIndex = uniqueQueueFamilies[i];
        queueCreateInfo.queueCount = 1;
        queueCreateInfo.pQueuePriorities = &queuePriority;
        queueCreateInfos[i] = queueCreateInfo;
    }

    // Specify device features to use
    VkPhysicalDeviceFeatures deviceFeatures = {0}, can;
    vkGetPhysicalDeviceFeatures(physicalDevice, &can);
    deviceFeatures.textureCompressionBC = can.textureCompressionBC;   // for .dds files

    // Build extension list; on macOS add portability_subset if the device exposes it
    uint32_t enabledExtCount = DEVICE_EXTENSION_COUNT;
    const char* extNames[8]; // enough headroom for future extensions
    for (uint32_t i = 0; i < DEVICE_EXTENSION_COUNT; i++) extNames[i] = DEVICE_EXTENSIONS[i];

#ifdef __APPLE__
    uint32_t availCount = 0;
    vkEnumerateDeviceExtensionProperties(physicalDevice, NULL, &availCount, NULL);
    VkExtensionProperties* avail = malloc(availCount * sizeof(VkExtensionProperties));
    if (avail) {
        vkEnumerateDeviceExtensionProperties(physicalDevice, NULL, &availCount, avail);
        for (uint32_t i = 0; i < availCount; i++) {
            if (strcmp(avail[i].extensionName, "VK_KHR_portability_subset") == 0) {
                extNames[enabledExtCount++] = "VK_KHR_portability_subset";
                break;
            }
        }
        free(avail);
    }
#endif

    // Create the logical device
    VkDeviceCreateInfo createInfo = {0};
    createInfo.sType                   = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount    = queueFamilyCount;
    createInfo.pQueueCreateInfos       = queueCreateInfos;
    createInfo.pEnabledFeatures        = &deviceFeatures;
    createInfo.enabledExtensionCount   = enabledExtCount;
    createInfo.ppEnabledExtensionNames = extNames;

    // Validation layers (deprecated for devices but included for compatibility)
    if (enableValidation) {
        createInfo.enabledLayerCount = VALIDATION_LAYER_COUNT;
        createInfo.ppEnabledLayerNames = VALIDATION_LAYERS;
    } else {
        createInfo.enabledLayerCount = 0;
    }

    VkResult result = vkCreateDevice(physicalDevice, &createInfo, NULL, device);
    free(queueCreateInfos);

    if (result != VK_SUCCESS) {
        fprintf(stderr, "[Opxium] Failed to create logical device (error: %d)\n", result);
        return OPXIUM_ERROR_VULKAN_FAILED;
    }

    // Retrieve queue handles
    vkGetDeviceQueue(*device, indices.graphicsFamily, 0, graphicsQueue);
    vkGetDeviceQueue(*device, indices.presentFamily, 0, presentQueue);

    printf("[Opxium] Logical device created\n");
    return OPXIUM_SUCCESS;
}

void opxium_destroy_logical_device(VkDevice device) {
    if (device != VK_NULL_HANDLE) {
        vkDestroyDevice(device, NULL);
        printf("[Opxium] Logical device destroyed\n");
    }
}
