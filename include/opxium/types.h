#ifndef OPXIUM_TYPES_H
#define OPXIUM_TYPES_H

#include <vulkan/vulkan.h>
#include <GLFW/glfw3.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct OpxiumEngine OpxiumEngine;
typedef struct OpxiumWindow OpxiumWindow;
typedef struct OpxiumRenderer OpxiumRenderer;

// Swap chain support details
typedef struct {
    VkSurfaceCapabilitiesKHR capabilities;
    uint32_t formatCount;
    VkSurfaceFormatKHR* formats;
    uint32_t presentModeCount;
    VkPresentModeKHR* presentModes;
} SwapChainSupportDetails;

// Queue family indices
typedef struct {
    int32_t graphicsFamily;
    int32_t presentFamily;
    bool graphicsFamilyHasValue;
    bool presentFamilyHasValue;
} QueueFamilyIndices;

// Engine configuration
typedef struct {
    const char* appName;
    uint32_t appVersion;
    int windowWidth;
    int windowHeight;
    bool enableValidation;
    const char* projectRoot; // game project directory (default ".")
    float fixedTimestep;     // seconds per simulation step (default 1/60)
    bool fullscreen;         // start filling the screen (default false)
    bool hotReload;          // read art, shaders and levels again when their files change (default true)
    bool debugView;          // F3 shows what is going on inside (see debug.h; default true)
    // Keeping the computer cool: none of this changes how a game plays
    bool vsync;              // at most one frame for each one the screen shows (default true)
    int  maxFps;             // at most this many frames a second; 0: as the screen allows (default 0,
                             // 30 when the picture is drawn by the processor because there is no GPU)
    int  backgroundFps;      // while the window is not in front (default 15; 0: as when in front)
    bool lowPower;           // for menus and games told in words: wait for input, and draw only when
                             // something happens (opx_redraw) or about 4 times a second (default false)
    bool pauseInBackground;  // the game's time stands still while another window is in front (default false)
    bool mods;               // players may put changes in a mods folder (see mods.h; default false)
    int  pictureMemory;      // megabytes of pictures you mean to stay under; over it you are told once (see memory.h; 0: no limit)
} OpxiumConfig;

// Result codes
typedef enum {
    OPXIUM_SUCCESS = 0,
    OPXIUM_ERROR_INIT_FAILED,
    OPXIUM_ERROR_WINDOW_FAILED,
    OPXIUM_ERROR_VULKAN_FAILED,
    OPXIUM_ERROR_DEVICE_NOT_FOUND,
    OPXIUM_ERROR_OUT_OF_MEMORY,
    OPXIUM_ERROR_PROJECT_INVALID,
} OpxiumResult;

#endif // OPXIUM_TYPES_H
