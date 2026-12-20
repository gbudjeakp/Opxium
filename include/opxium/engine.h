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
#include "sprite_renderer.h"
#include "camera.h"
#include "assets.h"
#include "scene.h"
#include "level.h"
#include "project.h"
#include "input.h"

#define MAX_FRAMES_IN_FLIGHT 2

typedef void (*OpxiumUpdateFn)(OpxiumEngine* engine, float dt, void* userData);
// Called once per frame to submit sprites for drawing (see opx_sprite_draw). Runs after the update
// callbacks, with engine->camera already sized to the window.
typedef void (*OpxiumDrawFn)(OpxiumEngine* engine, float dt, void* userData);
typedef void (*OpxiumUIFn)(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData);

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
    bool             listenerFollowsCamera;   // true to begin with; see "Sound with a place" in audio.h
    OPXUIContext     ui;

    // Project layout and named input actions (input/controls.json)
    OPXProject       project;
    OPXInput         input;

    // Sprites and the camera that maps world positions to the screen
    OPXSpriteRenderer sprites;
    OPXCamera         camera;
    bool              spritesReady;

    // Loaded files (see assets.h) and the current scene (see scene.h)
    OPXAssetMap       textureCache;
    OPXAssetMap       fontCache;
    OPXAssetMap       soundCache;
    OPXAssetMap       shaderCache;
    OPXSpawnRegistry  spawnTypes;
    OPXScene          scene;
    bool              sceneLoaded;
    char              pendingScene[OPX_SCENE_NAME_MAX];
    OPXLevelEntry     levels[OPX_MAX_LEVELS];   // written in C; see level.h
    int               levelCount;
    OPXArt**          arts;
    int               artCount;
    OPXAssetWatch*    watches;                  // files to read again when they change
    int               watchCount;
    uint64_t          sceneStamp;
    double            nextReloadCheck;

    // Clay-driven UI + its Vulkan renderer
    OPXUIRenderer    uiRenderer;
    OPXClayUI        clayUi;
    bool             uiReady;
    bool             mouseWasDown;
    double           lastFrameTime;
    float            deltaTime;

    // Game hooks
    OpxiumUpdateFn   updateFn;
    void*            updateUserData;
    OpxiumUpdateFn   fixedUpdateFn;
    void*            fixedUpdateUserData;
    float            fixedAccumulator;
    float            clearColor[4];   // linear RGBA behind everything; see opxium_engine_set_clear_color
    OpxiumDrawFn     drawFn;
    void*            drawUserData;
    OpxiumUIFn       uiFn;
    void*            uiUserData;

    // State
    bool isRunning;
    bool isDrawing;
    bool isInitialized;
};

// Engine lifecycle
OpxiumResult opxium_engine_init(OpxiumEngine* engine, const OpxiumConfig* config);
void opxium_engine_run(OpxiumEngine* engine);
void opxium_engine_shutdown(OpxiumEngine* engine);

// Called once per frame after input is polled (game logic). dt is seconds since the last frame, at
// most 0.25.
void opxium_engine_set_update_callback(OpxiumEngine* engine, OpxiumUpdateFn fn, void* userData);

// Called zero or more times per frame at a constant step (config.fixedTimestep), just before the
// physics step. Use it for movement and AI that must not depend on frame rate. dt is the step.
void opxium_engine_set_fixed_update_callback(OpxiumEngine* engine, OpxiumUpdateFn fn, void* userData);

// Fixed-timestep accumulator: adds frameDt and returns how many whole steps to run now (at most
// maxSteps). If the frame fell further behind than maxSteps, the backlog is dropped instead of
// spiralling.
int opxium_fixed_steps(float* accumulator, float frameDt, float step, int maxSteps);

// Called each frame after the update step; queue sprites here with opx_sprite_draw(&engine->sprites, ...).
void opxium_engine_set_draw_callback(OpxiumEngine* engine, OpxiumDrawFn fn, void* userData);

// Called each frame between opx_clay_ui_begin/end; declare Clay elements inside it.
void opxium_engine_set_ui_callback(OpxiumEngine* engine, OpxiumUIFn fn, void* userData);

// Colour (RGB, 0-255) the window is cleared to each frame, behind sprites and UI.
// A scene can set it with "background" in its JSON.
void opxium_engine_set_clear_color(OpxiumEngine* engine, uint8_t r, uint8_t g, uint8_t b);

// Fills the screen, or goes back to a window of the size it had before. Can be called any time;
// start in fullscreen with "fullscreen": true in config/game.json.
void opxium_engine_set_fullscreen(OpxiumEngine* engine, bool fullscreen);
bool opxium_engine_is_fullscreen(const OpxiumEngine* engine);

// Ends the main loop after the current frame
void opxium_engine_request_quit(OpxiumEngine* engine);

// Default configuration
OpxiumConfig opxium_default_config(void);

#endif 
