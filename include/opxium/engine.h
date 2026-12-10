#ifndef OPXIUM_ENGINE_H
#define OPXIUM_ENGINE_H

#include "types.h"
#include "window.h"
#include "swapchain.h"
#include "renderer.h"
#include "ecs.h"
#include "physics.h"
#include "audio.h"
#include "ui.h"
#include "ui_renderer.h"
#include "clay_ui.h"

#define MAX_FRAMES_IN_FLIGHT 2

// Main engine structure
struct OpxiumEngine {
    OpxiumConfig config;
    OpxiumWindow window;

    // Vulkan core
    VkInstance instance;
    VkSurfaceKHR surface;
    VkPhysicalDevice physicalDevice;
    VkDevice device;

    // Queues
    VkQueue graphicsQueue;
    VkQueue presentQueue;

    // Swapchain
    OpxiumSwapchain swapchain;

    // Renderer (render pass, framebuffers, command pool)
    OpxiumRenderer renderer;

    // Per-frame resources
    VkCommandBuffer commandBuffers[MAX_FRAMES_IN_FLIGHT];
    VkSemaphore imageAvailableSemaphores[MAX_FRAMES_IN_FLIGHT];
    VkSemaphore renderFinishedSemaphores[MAX_FRAMES_IN_FLIGHT];
    VkFence inFlightFences[MAX_FRAMES_IN_FLIGHT];
    uint32_t currentFrame;

    // Engine systems
    OPXWorld         ecs;
    OPXPhysicsWorld  physics;
    OPXAudio*        audio;
    OPXUIContext     ui;

    // Clay-driven UI + its Vulkan renderer
    OPXUIRenderer    uiRenderer;
    OPXClayUI        clayUi;
    bool             uiReady;
    bool             mouseWasDown;
    double           lastFrameTime;
    OPXSoundHandle   clickSound;

    // State
    bool isRunning;
    bool isInitialized;
};

// Engine lifecycle
OpxiumResult opxium_engine_init(OpxiumEngine* engine, const OpxiumConfig* config);
void opxium_engine_run(OpxiumEngine* engine);
void opxium_engine_shutdown(OpxiumEngine* engine);

// Default configuration
OpxiumConfig opxium_default_config(void);

#endif 
