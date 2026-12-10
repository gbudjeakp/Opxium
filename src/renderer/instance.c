#include "opxium/instance.h"
#include "opxium/window.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char* const VALIDATION_LAYERS[] = {
    "VK_LAYER_KHRONOS_validation"
};
const uint32_t VALIDATION_LAYER_COUNT = 1;

bool opxium_check_validation_layer_support(void) {
    uint32_t layerCount;
    vkEnumerateInstanceLayerProperties(&layerCount, NULL);

    VkLayerProperties* availableLayers = malloc(layerCount * sizeof(VkLayerProperties));
    if (!availableLayers) {
        return false;
    }
    vkEnumerateInstanceLayerProperties(&layerCount, availableLayers);

    for (uint32_t i = 0; i < VALIDATION_LAYER_COUNT; i++) {
        bool layerFound = false;
        
        for (uint32_t j = 0; j < layerCount; j++) {
            if (strcmp(VALIDATION_LAYERS[i], availableLayers[j].layerName) == 0) {
                layerFound = true;
                break;
            }
        }

        if (!layerFound) {
            free(availableLayers);
            return false;
        }
    }

    free(availableLayers);
    return true;
}

OpxiumResult opxium_instance_create(VkInstance* instance, const OpxiumConfig* config) {
    bool useValidation = config->enableValidation;

    if (useValidation && !opxium_check_validation_layer_support()) {
        fprintf(stderr, "[Opxium] Validation layers requested but not available — continuing without them\n");
        useValidation = false;
    }

    // Application info
    VkApplicationInfo appInfo = {0};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = config->appName;
    appInfo.applicationVersion = config->appVersion;
    appInfo.pEngineName = "Opxium";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = VK_API_VERSION_1_2;

    // Get required extensions from GLFW, adding portability extension on macOS
    uint32_t glfwExtensionCount = 0;
    const char** glfwExtensions = opxium_window_get_required_extensions(&glfwExtensionCount);

    uint32_t extensionCount = glfwExtensionCount;
    const char** extensions = glfwExtensions;

#ifdef __APPLE__
    extensionCount = glfwExtensionCount + 1;
    const char** extArray = malloc(extensionCount * sizeof(const char*));
    if (!extArray) return OPXIUM_ERROR_OUT_OF_MEMORY;
    for (uint32_t i = 0; i < glfwExtensionCount; i++) extArray[i] = glfwExtensions[i];
    extArray[glfwExtensionCount] = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME;
    extensions = extArray;
#endif

    // Create instance info
    VkInstanceCreateInfo createInfo = {0};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = extensionCount;
    createInfo.ppEnabledExtensionNames = extensions;
#ifdef __APPLE__
    createInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
#endif

    // Enable validation layers if available
    if (useValidation) {
        createInfo.enabledLayerCount = VALIDATION_LAYER_COUNT;
        createInfo.ppEnabledLayerNames = VALIDATION_LAYERS;
        printf("[Opxium] Validation layers enabled\n");
    } else {
        createInfo.enabledLayerCount = 0;
    }

    // Create the Vulkan instance
    VkResult result = vkCreateInstance(&createInfo, NULL, instance);
#ifdef __APPLE__
    free(extArray);
#endif
    if (result != VK_SUCCESS) {
        fprintf(stderr, "[Opxium] Failed to create Vulkan instance (error: %d)\n", result);
        return OPXIUM_ERROR_VULKAN_FAILED;
    }

    printf("[Opxium] Vulkan instance created\n");
    return OPXIUM_SUCCESS;
}

void opxium_instance_destroy(VkInstance instance) {
    if (instance != VK_NULL_HANDLE) {
        vkDestroyInstance(instance, NULL);
        printf("[Opxium] Vulkan instance destroyed\n");
    }
}
