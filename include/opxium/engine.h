#ifndef OPXIUM_ENGINE_H
#define OPXIUM_ENGINE_H

#include "events.h"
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
#include "widgets.h"
#include "sprite_renderer.h"
#include "camera.h"
#include "screen.h"
#include "assets.h"
#include "loading.h"
#include "scene.h"
#include "level.h"
#include "project.h"
#include "input.h"
#include "tween.h"
#include "popup.h"
#include "debug.h"
#include "console.h"
#include "editor.h"

#define MAX_FRAMES_IN_FLIGHT 2

// How long the last frame took, and where the time went: engine->stats. Times are in milliseconds.
// `busy` is the work of the frame, the parts below added up; `frame` also counts waiting for the
// screen, so at 60 frames a second it is about 16.7 however little there is to do. A game is fast
// enough while busy stays well under frame.
typedef struct {
    float    frame;          // from the start of one frame to the start of the next
    float    busy;           // all of the frame but the waiting
    float    update;         // your update and the update systems
    float    fixed;          // your fixed updates, fixed systems and physics, all steps together
    float    draw;           // the scene and your draw function
    float    ui;             // your UI function and laying it out
    float    record;         // sorting the sprites and handing everything to the GPU
    float    wait;           // the rest of the frame: mostly waiting for the GPU and the screen
    int      fixedSteps;     // how many fixed steps ran
    uint32_t sprites;        // drawn, after those off the screen were left out
    uint32_t spritesCulled;  // off the screen, so not drawn
    uint32_t drawCalls;      // batches of sprites the GPU was given; fewer is faster
    uint32_t tiles;          // of the sprites, map tiles drawn from chunks kept on the GPU
    uint32_t atlasPages;     // shared textures small pictures are packed into
} OPXFrameStats;

typedef void (*OpxiumUpdateFn)(OpxiumEngine* engine, float dt, void* userData);
// Called once per frame to submit sprites for drawing (see opx_sprite_draw). Runs after the update
// callbacks, with engine->camera already sized to the window.
typedef void (*OpxiumDrawFn)(OpxiumEngine* engine, float dt, void* userData);
typedef void (*OpxiumUIFn)(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData);

// A part of the window with a camera of its own
typedef struct {
    OPXCamera camera;   // move it like engine->camera; its viewW and viewH are set for you
    OPXRect   part;     // of the window: 0 to 1
} OPXView;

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

    // Project layout and named input actions (input/controls.json)
    OPXProject       project;
    OPXInput         input;
    OPXRawInput      rawInput;        // what the devices said this frame, or a recording of them
    struct OPXReplay* replay;         // see replay.h

    // Sprites and the camera that maps world positions to the screen
    OPXSpriteRenderer sprites;
    OPXCamera         camera;
    OPXShake          cameraShake;     // see opx_camera_shake
    OPXView           views[OPX_MAX_VIEWS];   // see opx_split_screen; used when there are two or more
    int               viewCount;
    int               viewNow;         // which of them is being drawn
    bool              spritesReady;
    OPXScreen         screen;          // light and effects over the whole picture, see screen.h

    // Loaded files (see assets.h) and the current scene (see scene.h)
    OPXAssetMap       textureCache;
    OPXAssetMap       fontCache;
    OPXAssetMap       soundCache;
    OPXAssetMap       shaderCache;
    OPXTextureHandle  joinedTiles;              // of a map with flipped tiles or several tilesets
    OPXStyleEntry*    styles;                   // see opx_assets_particles
    int               styleCount;
    OPXSpawnRegistry  spawnTypes;
    OPXScene          scene;
    bool              sceneLoaded;
    char              pendingScene[OPX_SCENE_NAME_MAX];
    Vec3              inSight[16];              // see opx_scene_keep_in_sight
    int               inSightCount;
    OPXLevelEntry     levels[OPX_MAX_LEVELS];   // written in C; see level.h
    int               levelCount;
    struct OPXLoader* loader;                   // reads files ahead, see loading.h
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
    uint32_t         navWasDown;      // keys and buttons that move between UI controls
    OPXFrameStats    stats;           // the last frame's timings and counts
    double           frameStart;
    double           lastFrameTime;
    float            deltaTime;       // the game's seconds since the last frame: 0 while paused (see below)

    // Time (see opx_pause, opx_time_scale and opx_hit_stop in shortcuts.h)
    float            realDeltaTime;   // seconds since the last frame, whatever the game's time does
    float            timeScale;       // 1 is normal, 0.5 slow motion
    bool             paused;
    float            hitStop;         // seconds the game's time stays stopped
    double           gameTime;        // seconds the game's time has run

    // The screen going dark and coming back (see opx_fade_out in shortcuts.h)
    float            fade, fadeTarget, fadeSpeed;   // 0 clear, 1 covered
    uint32_t         fadeColor;                     // 0xRRGGBB
    int              wipe;                          // OPXWipe
    Vec2             wipeCentre;                    // 0, 0: the middle
    char             fadeScene[OPX_SCENE_NAME_MAX]; // changed to once the screen is covered
    OPXSoundHandle   music;                         // see opx_music_play
    OPXPopup         popups[OPX_MAX_POPUPS];        // see popup.h
    int              popupCount;
    int              popupsMade;
    OPXConsole       console;                       // F4, see console.h
    OPXEditor        editor;                        // F2, see editor.h
    OPXDebug         debug;                         // what F3 shows, see debug.h
    OPXEvents        events;                        // the game's events, see events.h
    bool             memoryTold;                    // see opx_memory_check
    int              exitCode;                      // not 0 if a check failed. opx_game_run gives it back; do so in a main of your own
    bool             softwareGpu;     // no GPU: the picture is drawn by the processor (slower)
    char             savePicture[65]; // the slot to take a picture for, see opx_save_take_picture
    double           redrawUntil;     // lowPower: draw at the full rate until then (opx_redraw)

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
