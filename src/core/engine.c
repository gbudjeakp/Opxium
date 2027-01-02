#include "platform.h"
#include "opxium/engine.h"
#include "opxium/memory.h"
#include "opxium/shortcuts.h"
#include "opxium/jobs.h"
#include "opxium/access.h"
#include "../renderer/vk_util.h"
#include "opxium/replay.h"
#include "opxium/popup.h"
#include "opxium/widgets.h"
#include "opxium/instance.h"
#include "opxium/surface.h"
#include "opxium/device.h"
#include "opxium/renderer.h"
#include "opxium/ecs.h"
#include "opxium/physics.h"
#include "opxium/audio.h"
#include "opxium/project.h"
#include "opxium/input.h"
#include "opxium/run.h"
#include "../renderer/screenshot.h"
#include "../renderer/save_picture.h"
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#define OPX_MAX_FIXED_STEPS 5

// After a long pause (a dragged window, a sleeping laptop) the game carries on as if this much
// time had passed, so timers and animations do not leap ahead
#define OPX_MAX_FRAME_TIME 0.25

// How often to look whether art, shaders or levels were saved
#define OPX_RELOAD_CHECK_TIME 0.4

// OPXIUM_SCREENSHOT=<file.png> saves frame number OPXIUM_SCREENSHOT_FRAME (default 30) and then
// quits. Used for smoke tests and for the images in the docs. Such a run always ends: at that
// frame even if the picture cannot be taken, and after OPXIUM_SCREENSHOT_TIMEOUT seconds (default
// 120) if that frame is never reached, saying what it was waiting for.
static OPXScreenshot screenshot;
static const char*    screenshotPath;
static int            screenshotFrame = 30;
static int            framesDrawn;
static double         screenshotDeadline, screenshotLimit;

// GPU waits give up after this long and are tried again on the next turn of the loop, so a driver
// that never answers cannot hold the game (or the watchdog above) up for ever
#define OPX_GPU_WAIT_NS 2000000000ull

static bool capturing_this_frame(void) {
    return screenshotPath && screenshot.buffer && framesDrawn == screenshotFrame;
}

static OpxiumResult create_command_buffers(OpxiumEngine* engine) {
    VkCommandBufferAllocateInfo allocInfo = {0};
    allocInfo.sType              = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool        = engine->renderer.commandPool;
    allocInfo.level              = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = MAX_FRAMES_IN_FLIGHT;

    if (vkAllocateCommandBuffers(engine->device, &allocInfo, engine->commandBuffers) != VK_SUCCESS) {
        fprintf(stderr, "[Opxium] Failed to allocate command buffers\n");
        return OPXIUM_ERROR_VULKAN_FAILED;
    }

    printf("[Opxium] Command buffers allocated\n");
    return OPXIUM_SUCCESS;
}

static OpxiumResult create_sync_objects(OpxiumEngine* engine) {
    VkSemaphoreCreateInfo semInfo = {0};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkFenceCreateInfo fenceInfo = {0};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT; // pre-signaled so first frame doesn't stall

    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        if (vkCreateSemaphore(engine->device, &semInfo, NULL, &engine->imageAvailableSemaphores[i]) != VK_SUCCESS ||
            vkCreateSemaphore(engine->device, &semInfo, NULL, &engine->renderFinishedSemaphores[i]) != VK_SUCCESS ||
            vkCreateFence(engine->device, &fenceInfo, NULL, &engine->inFlightFences[i]) != VK_SUCCESS) {
            fprintf(stderr, "[Opxium] Failed to create sync objects for frame %d\n", i);
            return OPXIUM_ERROR_VULKAN_FAILED;
        }
    }

    printf("[Opxium] Sync objects created\n");
    return OPXIUM_SUCCESS;
}

static float ms_since(double start) { return (float)((glfwGetTime() - start) * 1000.0); }

static void record_command_buffer(OpxiumEngine* engine, VkCommandBuffer cmd, uint32_t imageIndex) {
    VkCommandBufferBeginInfo beginInfo = {0};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vkBeginCommandBuffer(cmd, &beginInfo);

    if (engine->uiReady) opx_uirender_upload(&engine->uiRenderer, cmd);   // not allowed inside a pass
    opx_screen_record(engine, cmd, imageIndex);
    if (capturing_this_frame()) opx_screenshot_record(&screenshot, cmd, engine->swapchain.images[imageIndex], VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
    vkEndCommandBuffer(cmd);
}

static bool window_is_minimized(OpxiumEngine* engine) {
    int width, height;
    opxium_window_get_framebuffer_size(&engine->window, &width, &height);
    return width <= 0 || height <= 0;
}

// The window changed size: everything that is as big as the window has to be made again
static void resize_swapchain(OpxiumEngine* engine) {
    engine->window.framebufferResized = false;
    vkDeviceWaitIdle(engine->device);
    opx_screen_resized(engine);
    VkFormat format = engine->swapchain.imageFormat;
    if (opxium_swapchain_create(engine->physicalDevice, engine->device, engine->surface, &engine->window,
                                &engine->swapchain) != OPXIUM_SUCCESS ||
        engine->swapchain.imageFormat != format ||   // the pipelines were built for the old format
        opxium_renderer_resize(engine->device, &engine->swapchain, &engine->renderer) != OPXIUM_SUCCESS) {
        fprintf(stderr, "[Opxium] Could not adapt to the new window size; stopping\n");
        engine->isRunning = false;
        return;
    }
    if (screenshot.buffer) {
        opx_screenshot_destroy(&screenshot, engine->device);
        if (!opx_screenshot_create(&screenshot, engine->device, engine->physicalDevice, engine->swapchain.imageFormat,
                                   engine->swapchain.extent))
            fprintf(stderr, "[Opxium] Screenshots unavailable on this device\n");
    }
}

static void update_sprites(OpxiumEngine* engine, uint32_t frame) {
    int winW, winH;
    glfwGetWindowSize(engine->window.handle, &winW, &winH);
    engine->camera.viewW = (float)winW;
    engine->camera.viewH = (float)winH;
    engine->sprites.time = (float)glfwGetTime();
    engine->camera.shake = vec2_scale(opx_shake_update(&engine->cameraShake, engine->realDeltaTime), opx_ui_motion());
    opx_access_frame(engine);
    opx_sprites_begin(&engine->sprites, frame, (float)winW, (float)winH);
    if (winW <= 0 || winH <= 0) return;
    opx_views_measure(engine);
    const OPXCamera whole = engine->camera;
    const int views = engine->viewCount > 1 ? engine->viewCount : 1;
    for (int v = 0; v < views; v++) {
        engine->viewNow = v;
        if (views > 1) {
            engine->camera = engine->views[v].camera;
            engine->camera.shake = whole.shake;
            opx_sprites_view(&engine->sprites, (OPXRect){engine->views[v].part.x * whole.viewW, engine->views[v].part.y * whole.viewH, engine->camera.viewW, engine->camera.viewH});
        }
        opx_scene_draw(engine);
        if (engine->drawFn) engine->drawFn(engine, v == 0 ? engine->deltaTime : 0.0f, engine->drawUserData);
        opx_debug_draw(engine);
        opx_editor_draw(engine);
        opx_screen_view_end(engine, v);
        if (views > 1) engine->views[v].camera = engine->camera;   // moved while drawing
    }
    if (views > 1) engine->camera = whole;
    engine->viewNow = 0;
}

// Arrow keys, Enter and Escape, and the first gamepad's d-pad, A and B, for moving between UI
// controls. Each counts on the frame it goes down.
static void read_navigation(OpxiumEngine* engine, OPXUIInput* input) {
    const OPXRawInput* raw = &engine->rawInput;
    bool typing = engine->input.textField != NULL || engine->input.waitForRelease;   // the keys are words now
    bool held[6] = {
        (!typing && raw->keys[GLFW_KEY_UP]) || (raw->hasPad && raw->padButtons[GLFW_GAMEPAD_BUTTON_DPAD_UP]),
        (!typing && raw->keys[GLFW_KEY_DOWN]) || (raw->hasPad && raw->padButtons[GLFW_GAMEPAD_BUTTON_DPAD_DOWN]),
        (!typing && raw->keys[GLFW_KEY_LEFT]) || (raw->hasPad && raw->padButtons[GLFW_GAMEPAD_BUTTON_DPAD_LEFT]),
        (!typing && raw->keys[GLFW_KEY_RIGHT]) || (raw->hasPad && raw->padButtons[GLFW_GAMEPAD_BUTTON_DPAD_RIGHT]),
        (!typing && (raw->keys[GLFW_KEY_ENTER] || raw->keys[GLFW_KEY_KP_ENTER])) ||
            (raw->hasPad && raw->padButtons[GLFW_GAMEPAD_BUTTON_A]),
        (!typing && raw->keys[GLFW_KEY_ESCAPE]) || (raw->hasPad && raw->padButtons[GLFW_GAMEPAD_BUTTON_B]),
    };
    bool* pressed[6] = {&input->navUp, &input->navDown, &input->navLeft, &input->navRight, &input->navAccept, &input->navBack};
    uint32_t now = 0;
    for (int i = 0; i < 6; i++) {
        if (held[i]) now |= 1u << i;
        *pressed[i] = held[i] && !(engine->navWasDown & (1u << i));
    }
    engine->navWasDown = now;
}

// The rectangles of a wipe, over the UI
static void wipe_rects(OPXUIRenderer* r, OPXRect box, const void* data) {
    const OpxiumEngine* engine = data;
    const float t = engine->fade, w = box.w, h = box.h;
    const uint8_t red = (uint8_t)(engine->fadeColor >> 16), green = (uint8_t)(engine->fadeColor >> 8), blue = (uint8_t)engine->fadeColor;
    #define COVER(x, y, rw, rh) opx_uirender_rect(r, (x), (y), (rw), (rh), red, green, blue, 255)
    if (engine->wipe == OPX_WIPE_LEFT) {
        if (engine->fadeTarget >= 1.0f) COVER(0, 0, w * t, h);
        else COVER(w * (1 - t), 0, w * t, h);
    } else if (engine->wipe == OPX_WIPE_BLINDS) {
        enum { SLATS = 12 };
        for (int i = 0; i < SLATS; i++) COVER(0, floorf(h * (float)i / SLATS), w, ceilf(h / SLATS * t));
    } else if (engine->wipe == OPX_WIPE_TILES) {
        const float size = fmaxf(w, h) / 16.0f, most = w / size + h / size;
        for (float y = 0; y * size < h; y++)
            for (float x = 0; x * size < w; x++) {
                const float in = ceilf(size * opx_clamp01(t * 2.0f - (x + y) / most)), rest = (size - in) * 0.5f;
                if (in > 0) COVER(floorf(x * size + rest), floorf(y * size + rest), in + 1, in + 1);
            }
    } else {   // a circle that is left, line by line
        const bool middle = engine->wipeCentre.x == 0 && engine->wipeCentre.y == 0;
        const Vec2 c = middle ? vec2(w * 0.5f, h * 0.5f) : engine->wipeCentre;
        const float radius = vec2_len(vec2(fmaxf(c.x, w - c.x), fmaxf(c.y, h - c.y))) * (1 - t), line = 3;
        for (float y = 0; y < h; y += line) {
            const float d = y + line * 0.5f - c.y, half = radius * radius > d * d ? sqrtf(radius * radius - d * d) : 0;
            const float left = half > 0 ? opx_clamp(c.x - half, 0, w) : w, right = half > 0 ? opx_clamp(c.x + half, 0, w) : w;
            if (left > 0) COVER(0, y, left, line);
            if (right < w) COVER(right, y, w - right, line);
        }
    }
    #undef COVER
}

static void draw_cover(OpxiumEngine* engine, float w, float h) {
    if (engine->fade <= 0.0f) return;
    const uint32_t c = engine->fadeColor;
    if (engine->wipe == OPX_WIPE_FADE || engine->fade >= 1.0f) {
        opx_ui_cover((Clay_Color){(float)((c >> 16) & 0xFF), (float)((c >> 8) & 0xFF), (float)(c & 0xFF), 255.0f * engine->fade});
        return;
    }
    CLAY_AUTO_ID({.layout = {.sizing = {CLAY_SIZING_FIXED(w), CLAY_SIZING_FIXED(h)}},
                  .floating = {.attachTo = CLAY_ATTACH_TO_ROOT, .zIndex = 32767}, .custom = {.customData = opx_ui_custom(&engine->clayUi, wipe_rects, engine)}}) {}
}

static void update_ui(OpxiumEngine* engine, uint32_t frame) {
    // Layout is in logical window units; the swapchain may be larger on HiDPI displays
    int winW, winH;
    glfwGetWindowSize(engine->window.handle, &winW, &winH);
    if (winW <= 0 || winH <= 0) {
        opx_uirender_begin(&engine->uiRenderer, frame, 1, 1, 1);
        return;
    }

    const bool down = engine->rawInput.mouse[GLFW_MOUSE_BUTTON_LEFT];

    OPXUIInput input = {0};
    input.mouseX        = engine->rawInput.mousePosition.x;
    input.mouseY        = engine->rawInput.mousePosition.y;
    input.mouseDown     = down;
    input.mouseClicked  = down && !engine->mouseWasDown;
    input.mouseReleased = !down && engine->mouseWasDown;
    input.scroll        = engine->input.scroll;
    engine->mouseWasDown = down;
    read_navigation(engine, &input);

    opx_uirender_begin(&engine->uiRenderer, frame, (float)winW, (float)winH,
                       (float)engine->swapchain.extent.width / (float)winW);
    // The UI keeps moving while the game is paused
    opx_clay_ui_begin(&engine->clayUi, &input, (float)winW, (float)winH, engine->realDeltaTime);
    opx_popups_draw(engine);   // handed in before the UI is, so they lie under it
    opx_debug_words(engine);
    if (engine->uiFn && !engine->editor.open) engine->uiFn(engine, &input, engine->realDeltaTime, engine->uiUserData);
    opx_editor_ui(engine);
    opx_debug_ui(engine);
    opx_console_ui(engine);
    draw_cover(engine, (float)winW, (float)winH);
    opx_clay_ui_end(&engine->clayUi, engine->realDeltaTime);
}

static bool screenshot_overdue(OpxiumEngine* engine, const char* waitingFor) {
    if (!screenshotPath || glfwGetTime() < screenshotDeadline) return false;
    int w = 0, h = 0;
    opxium_window_get_framebuffer_size(&engine->window, &w, &h);
    fprintf(stderr, "[Opxium] No screenshot after %.0f seconds: %d of %d frames drawn, window %d x %d, waiting for %s; stopping\n",
            screenshotLimit, framesDrawn, screenshotFrame, w, h, waitingFor);
    engine->isRunning = false;
    return true;
}

static bool replayFromStart;   // the program was started to play a recording, so it ends with it

// A test by picture, see replay.h
static void compare_with_golden(OpxiumEngine* engine) {
    const char* golden = getenv("OPXIUM_GOLDEN");
    if (!golden || !*golden) return;
    FILE* there = fopen(golden, "rb");
    if (!there) {
        size_t size = 0;
        unsigned char* bytes = opx_vk_read_file(screenshotPath, &size);
        FILE* out = bytes ? fopen(golden, "wb") : NULL;
        if (out && fwrite(bytes, 1, size, out) == size) printf("[Opxium] %s did not exist: this picture is it now\n", golden);
        else fprintf(stderr, "[Opxium] Could not write %s\n", golden);
        if (out) fclose(out);
        free(bytes);
        return;
    }
    fclose(there);
    const char* allowed = getenv("OPXIUM_GOLDEN_MAX");   // per cent
    const float differs = opx_picture_difference(screenshotPath, golden) * 100, most = allowed ? (float)atof(allowed) : 0.2f;
    const bool bad = differs < 0 || differs > most;
    if (bad) engine->exitCode = 1;
    if (differs < 0) fprintf(stderr, "[Opxium] %s cannot be compared with %s: another size, or no picture\n", screenshotPath, golden);
    else fprintf(bad ? stderr : stdout, "[Opxium] The picture differs %.3f%% from %s (%.3f%% is allowed)\n", (double)differs, golden, (double)most);
}

static void draw_one_frame(OpxiumEngine* engine) {
    uint32_t frame = engine->currentFrame;

    if (window_is_minimized(engine)) {
        if (screenshot_overdue(engine, "the window to get a size")) return;
        glfwWaitEventsTimeout(0.05);   // nothing to draw on; do not spin
        return;
    }
    if (engine->window.framebufferResized) resize_swapchain(engine);
    if (!engine->isRunning) return;

    if (vkWaitForFences(engine->device, 1, &engine->inFlightFences[frame], VK_TRUE, OPX_GPU_WAIT_NS) == VK_TIMEOUT) {
        if (!screenshot_overdue(engine, "the GPU to finish a frame"))
            fprintf(stderr, "[Opxium] The GPU has not finished a frame in 2 seconds; still waiting\n");
        return;
    }
    if (screenshot_overdue(engine, "frames to be drawn")) return;
    double t = glfwGetTime();
    if (engine->spritesReady) update_sprites(engine, frame);
    opx_screen_prepare(engine, frame);
    engine->stats.draw = ms_since(t);
    t = glfwGetTime();
    if (engine->uiReady) update_ui(engine, frame);
    engine->stats.ui = ms_since(t);

    uint32_t imageIndex;
    VkResult result = vkAcquireNextImageKHR(engine->device, engine->swapchain.handle,
                                            OPX_GPU_WAIT_NS, engine->imageAvailableSemaphores[frame],
                                            VK_NULL_HANDLE, &imageIndex);
    if (result == VK_TIMEOUT || result == VK_NOT_READY) {
        if (!screenshot_overdue(engine, "the window to give an image to draw on"))
            fprintf(stderr, "[Opxium] The window has not given an image to draw on in 2 seconds; still waiting\n");
        return;
    }
    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        engine->window.framebufferResized = true;   // remade at the start of the next frame
        return;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        fprintf(stderr, "[Opxium] Could not get an image to draw on (error: %d); stopping\n", result);
        engine->isRunning = false;
        return;
    }

    vkResetFences(engine->device, 1, &engine->inFlightFences[frame]);
    vkResetCommandBuffer(engine->commandBuffers[frame], 0);
    t = glfwGetTime();
    record_command_buffer(engine, engine->commandBuffers[frame], imageIndex);
    engine->stats.record    = ms_since(t);
    engine->stats.sprites   = engine->sprites.drawn;
    engine->stats.spritesCulled = engine->sprites.culled;
    engine->stats.drawCalls = engine->sprites.drawCalls;
    engine->stats.tiles = engine->sprites.tilesDrawn;
    engine->stats.atlasPages = (uint32_t)opx_atlas_pages(&engine->sprites);

    VkSemaphore waitSems[]   = {engine->imageAvailableSemaphores[frame]};
    VkSemaphore signalSems[] = {engine->renderFinishedSemaphores[frame]};
    VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};

    VkSubmitInfo submitInfo = {0};
    submitInfo.sType                = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount   = 1;
    submitInfo.pWaitSemaphores      = waitSems;
    submitInfo.pWaitDstStageMask    = waitStages;
    submitInfo.commandBufferCount   = 1;
    submitInfo.pCommandBuffers      = &engine->commandBuffers[frame];
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores    = signalSems;

    result = vkQueueSubmit(engine->graphicsQueue, 1, &submitInfo, engine->inFlightFences[frame]);
    if (result != VK_SUCCESS) {
        fprintf(stderr, "[Opxium] The GPU refused a frame (error: %d); stopping\n", result);
        engine->isRunning = false;
        return;
    }

    opx_save_picture_finish(engine);

    VkSwapchainKHR swapchains[] = {engine->swapchain.handle};
    VkPresentInfoKHR presentInfo = {0};
    presentInfo.sType              = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores    = signalSems;
    presentInfo.swapchainCount     = 1;
    presentInfo.pSwapchains        = swapchains;
    presentInfo.pImageIndices      = &imageIndex;

    result = vkQueuePresentKHR(engine->presentQueue, &presentInfo);
    if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR) {
        engine->window.framebufferResized = true;
    } else if (result != VK_SUCCESS) {
        fprintf(stderr, "[Opxium] Could not show a frame (error: %d); stopping\n", result);
        engine->isRunning = false;
    }
    if (capturing_this_frame()) {
        vkDeviceWaitIdle(engine->device);
        if (opx_screenshot_save(&screenshot, engine->device, screenshotPath))
            { printf("[Opxium] Saved screenshot %s\n", screenshotPath); compare_with_golden(engine); }
        else
            fprintf(stderr, "[Opxium] Could not save screenshot %s\n", screenshotPath);
        engine->isRunning = false;
    } else if (screenshotPath && framesDrawn >= screenshotFrame) {
        fprintf(stderr, "[Opxium] Frame %d drawn but no screenshot taken (screenshots are unavailable on this device); stopping\n", framesDrawn);
        engine->isRunning = false;
    }
    framesDrawn++;
    engine->currentFrame = (frame + 1) % MAX_FRAMES_IN_FLIGHT;
}

static void draw_frame(OpxiumEngine* engine) {
    if (engine->isDrawing) return;   // a game changing to fullscreen from its draw or UI callback
    engine->isDrawing = true;
    draw_one_frame(engine);
    opx_screen_clear(engine);
    engine->inSightCount = 0;
    engine->isDrawing = false;
}

// While a window edge is being dragged some systems hold up the main loop, so the picture would
// stretch until the mouse is let go. The window asks for a redraw instead; time stands still.
static void redraw_while_resizing(void* userData) {
    OpxiumEngine* engine = userData;
    if (!engine->isRunning) return;
    engine->deltaTime = engine->realDeltaTime = 0.0f;
    draw_frame(engine);
}

OpxiumConfig opxium_default_config(void) {
    OpxiumConfig config = {0};
    config.appName = "Opxium Application";
    config.appVersion = VK_MAKE_VERSION(1, 0, 0);
    config.windowWidth = 800;
    config.windowHeight = 600;
    config.enableValidation = true;
    config.projectRoot = ".";
    config.fixedTimestep = 1.0f / 60.0f;
    config.fullscreen = false;
    config.hotReload = true;
    config.debugView = true;
    config.vsync = true;
    config.maxFps = 0;
    config.backgroundFps = 15;
    config.lowPower = false;
    return config;
}

OpxiumResult opxium_engine_init(OpxiumEngine* engine, const OpxiumConfig* requested) {
    printf("[Opxium] Initializing engine...\n");

    // Clear engine state
    memset(engine, 0, sizeof(OpxiumEngine));
    engine->config = *requested;
    const OpxiumConfig* config = &engine->config;

    OpxiumResult result;

    // The project layout is mandatory; config/game.json may override window settings
    char packed[OPX_PATH_MAX];
    const char* root = requested->projectRoot;
    if ((!root || !*root || strcmp(root, ".") == 0) && opx_project_find_shared(packed, sizeof(packed))) root = packed;
    result = opx_project_open(&engine->project, root);
    if (result != OPXIUM_SUCCESS) return result;
    opx_project_load_config(&engine->project, &engine->config);
    printf("[Opxium] Project: %s\n", engine->project.root);

    result = opxium_window_create(&engine->window, config->windowWidth, config->windowHeight, config->appName);
    if (result != OPXIUM_SUCCESS) {
        return result;
    }

    result = opxium_instance_create(&engine->instance, config);
    if (result != OPXIUM_SUCCESS) {
        opxium_window_destroy(&engine->window);
        return result;
    }

    result = opxium_surface_create(engine->instance, &engine->window, &engine->surface);
    if (result != OPXIUM_SUCCESS) {
        opxium_instance_destroy(engine->instance);
        opxium_window_destroy(&engine->window);
        return result;
    }

    result = opxium_pick_physical_device(engine->instance, engine->surface, &engine->physicalDevice);
    if (result != OPXIUM_SUCCESS) {
        opxium_surface_destroy(engine->instance, engine->surface);
        opxium_instance_destroy(engine->instance);
        opxium_window_destroy(&engine->window);
        return result;
    }

    VkPhysicalDeviceProperties gpu;
    vkGetPhysicalDeviceProperties(engine->physicalDevice, &gpu);
    engine->softwareGpu = gpu.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
    if (engine->softwareGpu && config->maxFps == 0)
        printf("[Opxium] No GPU: the processor draws, at most 30 frames a second (\"maxFps\" in config/game.json changes it)\n");
    opxium_swapchain_set_vsync(config->vsync);

    result = opxium_create_logical_device(
        engine->physicalDevice,
        engine->surface,
        &engine->device,
        &engine->graphicsQueue,
        &engine->presentQueue,
        config->enableValidation
    );
    if (result != OPXIUM_SUCCESS) {
        opxium_surface_destroy(engine->instance, engine->surface);
        opxium_instance_destroy(engine->instance);
        opxium_window_destroy(&engine->window);
        return result;
    }

    result = opxium_swapchain_create(
        engine->physicalDevice,
        engine->device,
        engine->surface,
        &engine->window,
        &engine->swapchain
    );
    if (result != OPXIUM_SUCCESS) {
        opxium_destroy_logical_device(engine->device);
        opxium_surface_destroy(engine->instance, engine->surface);
        opxium_instance_destroy(engine->instance);
        opxium_window_destroy(&engine->window);
        return result;
    }

    result = opxium_renderer_create(engine->device, engine->physicalDevice,
                                    engine->surface, &engine->swapchain,
                                    &engine->renderer);
    if (result != OPXIUM_SUCCESS) {
        opxium_swapchain_destroy(engine->device, &engine->swapchain);
        opxium_destroy_logical_device(engine->device);
        opxium_surface_destroy(engine->instance, engine->surface);
        opxium_instance_destroy(engine->instance);
        opxium_window_destroy(&engine->window);
        return result;
    }

    result = create_command_buffers(engine);
    if (result != OPXIUM_SUCCESS) {
        opxium_renderer_destroy(engine->device, &engine->renderer);
        opxium_swapchain_destroy(engine->device, &engine->swapchain);
        opxium_destroy_logical_device(engine->device);
        opxium_surface_destroy(engine->instance, engine->surface);
        opxium_instance_destroy(engine->instance);
        opxium_window_destroy(&engine->window);
        return result;
    }

    result = create_sync_objects(engine);
    if (result != OPXIUM_SUCCESS) {
        opx_audio_destroy(engine->audio);
        opxium_renderer_destroy(engine->device, &engine->renderer);
        opxium_swapchain_destroy(engine->device, &engine->swapchain);
        opxium_destroy_logical_device(engine->device);
        opxium_surface_destroy(engine->instance, engine->surface);
        opxium_instance_destroy(engine->instance);
        opxium_window_destroy(&engine->window);
        return result;
    }

    // Engine systems
    opx_world_init(&engine->ecs);
    opx_physics_init(&engine->physics);
    engine->listenerFollowsCamera = true;
    if (!opx_audio_init(&engine->audio)) {
        fprintf(stderr, "[Opxium] Audio init failed — continuing without audio\n");
        engine->audio = NULL;
    }

    opx_input_init(&engine->input, engine->window.handle);
    if (opx_platform_pad_in_x_mode())
        fprintf(stderr, "[Opxium Input] There is a Logitech gamepad, but macOS cannot use it in X mode. "
                        "Put the X/D switch on the gamepad at D\n");
    if (opx_input_load_map(&engine->input, &engine->project, "controls.json"))
        opx_input_load_player_map(&engine->input, &engine->project);

    engine->clearColor[0] = 0.08f; engine->clearColor[1] = 0.08f; engine->clearColor[2] = 0.12f; engine->clearColor[3] = 1.0f;

    // Sprites are non-fatal too: without them the window still shows the UI
    opx_screen_init(engine);
    engine->camera = opx_camera_default();
    engine->cameraShake = opx_shake_make(12.0f);
    engine->timeScale = 1.0f;
    engine->debug.speed = 1.0f;
    engine->joinedTiles = OPX_INVALID_TEXTURE;
    const char* debug = getenv("OPXIUM_DEBUG");   // 1: open from the start, for pictures
    if (debug && strcmp(debug, "1") == 0) engine->debug.open = true;
    engine->music = OPX_INVALID_SOUND;
    {
        char spriteVert[OPX_PATH_MAX], spriteFrag[OPX_PATH_MAX];
        if (opx_engine_resource_path("build/shaders/sprite.vert.spv", spriteVert, sizeof(spriteVert)) &&
            opx_engine_resource_path("build/shaders/sprite.frag.spv", spriteFrag, sizeof(spriteFrag)) &&
            opx_sprites_create(&engine->sprites, engine->device, engine->physicalDevice,
                               engine->graphicsQueue, engine->renderer.commandPool,
                               engine->renderer.renderPass, engine->swapchain.imageFormat,
                               spriteVert, spriteFrag) == OPXIUM_SUCCESS)
            engine->spritesReady = true;
        else
            fprintf(stderr, "[Opxium] Sprites disabled (is the engine built? set OPXIUM_ROOT if it moved)\n");
    }

    // GUI is non-fatal: without it the window just shows the clear color
    char vertPath[OPX_PATH_MAX], fragPath[OPX_PATH_MAX], fontPath[OPX_PATH_MAX];
    if (opx_engine_resource_path("build/shaders/ui.vert.spv", vertPath, sizeof(vertPath)) &&
        opx_engine_resource_path("build/shaders/ui.frag.spv", fragPath, sizeof(fragPath)) &&
        opx_engine_resource_path("resources/fonts/default.ttf", fontPath, sizeof(fontPath))) {
        result = opx_uirender_create(&engine->uiRenderer, engine->device, engine->physicalDevice,
                                     engine->renderer.renderPass, engine->swapchain.imageFormat,
                                     vertPath, fragPath, fontPath, engine->spritesReady ? &engine->sprites : NULL);
    } else {
        result = OPXIUM_ERROR_INIT_FAILED;
    }
    if (result == OPXIUM_SUCCESS) {
        int winW, winH;
        glfwGetWindowSize(engine->window.handle, &winW, &winH);
        engine->uiReady = opx_clay_ui_init(&engine->clayUi, &engine->uiRenderer, (float)winW, (float)winH);
        engine->clayUi.keyboard = &engine->input;
        if (!engine->uiReady) opx_uirender_destroy(&engine->uiRenderer);
    }
    if (!engine->uiReady) fprintf(stderr, "[Opxium] UI disabled (is the engine built? set OPXIUM_ROOT if it moved)\n");
    if (config->fullscreen) opxium_window_set_fullscreen(&engine->window, true);
    engine->lastFrameTime = glfwGetTime();

    screenshotPath = getenv("OPXIUM_SCREENSHOT");
    if (screenshotPath && *screenshotPath) {
        const char* frame = getenv("OPXIUM_SCREENSHOT_FRAME");
        if (frame && atoi(frame) > 0) screenshotFrame = atoi(frame);
        framesDrawn = 0;
        const char* limit = getenv("OPXIUM_SCREENSHOT_TIMEOUT");
        screenshotLimit    = limit && atof(limit) > 0 ? atof(limit) : 120.0;
        screenshotDeadline = engine->lastFrameTime + screenshotLimit;
        if (!opx_screenshot_create(&screenshot, engine->device, engine->physicalDevice,
                                   engine->swapchain.imageFormat, engine->swapchain.extent))
            fprintf(stderr, "[Opxium] Screenshots unavailable on this device\n");
    } else {
        screenshotPath = NULL;
    }

    const char* record = getenv("OPXIUM_RECORD");
    const char* replay = getenv("OPXIUM_REPLAY");
    if (replay && *replay) replayFromStart = opx_replay_play(engine, replay);
    else if (record && *record) opx_replay_record(engine, record);

    engine->isInitialized = true;
    engine->isRunning = true;
    engine->window.onRefresh = redraw_while_resizing;
    engine->window.refreshUserData = engine;

    printf("[Opxium] Engine initialized successfully\n");
    return OPXIUM_SUCCESS;
}

// Between frames the engine sleeps instead of drawing frames nobody needs: to the frame rate it
// may draw at (maxFps, 30 without a GPU, backgroundFps behind other windows), and in lowPower
// until there is input, something asks for frames, or a quarter of a second has gone by.
#define OPX_IDLE_FRAME_TIME 0.25
#define OPX_AWAKE_AFTER_INPUT 0.5

static int frame_rate_cap(const OpxiumEngine* engine) {
    int fps = engine->config.maxFps;
    if (fps == 0 && engine->softwareGpu) fps = 30;
    if (screenshotPath) return fps;   // a test is not slowed by a window that lost focus
    int behind = engine->config.backgroundFps;
    if (behind > 0 && !glfwGetWindowAttrib(engine->window.handle, GLFW_FOCUSED) && (fps == 0 || behind < fps)) fps = behind;
    return fps;
}

static void wait_for_next_frame(OpxiumEngine* engine) {
    int fps = frame_rate_cap(engine);
    double interval = fps > 0 ? 1.0 / fps : 0.0;
    double now = glfwGetTime();
    bool idle = engine->config.lowPower && !screenshotPath && now >= engine->redrawUntil && !opx_fading(engine);
    if (idle && interval < OPX_IDLE_FRAME_TIME) interval = OPX_IDLE_FRAME_TIME;
    double target = engine->frameStart + interval;
    while (now < target - 0.0005 && engine->isRunning && !opxium_window_should_close(&engine->window)) {
        glfwWaitEventsTimeout(target - now);   // input is still taken in while waiting
        double woke = glfwGetTime();
        if (idle && woke < target - 0.0005) {   // woken by input: answer it at once, at the full rate
            engine->redrawUntil = woke + OPX_AWAKE_AFTER_INPUT;
            return;
        }
        now = woke;
    }
}

void opxium_engine_run(OpxiumEngine* engine) {
    if (!engine->isInitialized) {
        fprintf(stderr, "[Opxium] Engine not initialized\n");
        return;
    }

    const char* check = getenv("OPXIUM_CHECK");
    if (check && strcmp(check, "1") == 0) {
        engine->exitCode = opx_levels_check(engine) > 0;
        return;
    }
    printf("[Opxium] Entering main loop\n");

    while (!opxium_window_should_close(&engine->window) && engine->isRunning) {
        opxium_window_poll_events();
        if (engine->config.hotReload && glfwGetTime() >= engine->nextReloadCheck) {
            opx_assets_reload_changed(engine);
            engine->nextReloadCheck = glfwGetTime() + OPX_RELOAD_CHECK_TIME;
        }
        opx_loader_update(engine);
        opx_scene_apply_pending(engine);
        double now = glfwGetTime();
        float real = (float)fmin(now - engine->lastFrameTime, OPX_MAX_FRAME_TIME);
        engine->lastFrameTime = now;
        opx_input_read(&engine->input, &engine->rawInput);
        if (engine->replay && !opx_replay_frame(engine->replay, &engine->rawInput, &real)) {
            const bool played = opx_replay_playing(engine);
            opx_replay_stop(engine);
            real = 0;
            if (played && replayFromStart) opxium_engine_request_quit(engine);
        }
        opx_input_update_from(&engine->input, &engine->rawInput);
        // The game's time: stopped while paused or in a hit stop, slower or faster with timeScale
        engine->realDeltaTime = real;
        const bool away = engine->config.pauseInBackground && !screenshotPath && !engine->replay && !glfwGetWindowAttrib(engine->window.handle, GLFW_FOCUSED);
        float scale = engine->paused || away || engine->hitStop > 0.0f ? 0.0f : fmaxf(engine->timeScale, 0.0f);
        engine->hitStop = fmaxf(engine->hitStop - real, 0.0f);
        opx_debug_update(engine);
        opx_console_update(engine);
        opx_editor_update(engine);
        opx_memory_check(engine);
        engine->deltaTime = opx_debug_time(engine, real * scale);
        engine->gameTime += engine->deltaTime;
        opx_popups_update(engine, engine->deltaTime);
        opx_fade_update(engine, real);
        opx_audio_update(engine->audio, real);

        OPXFrameStats* stats = &engine->stats;
        if (engine->frameStart > 0.0) {
            stats->frame = ms_since(engine->frameStart);
            stats->busy  = stats->update + stats->fixed + stats->draw + stats->ui + stats->record;
            stats->wait  = fmaxf(stats->frame - stats->busy, 0.0f);
        }
        engine->frameStart = now;
        double t = glfwGetTime();
        if (!engine->editor.open) {   // while a level is being changed the keys are the editor's
            if (engine->updateFn) engine->updateFn(engine, engine->deltaTime, engine->updateUserData);
            opx_world_run_systems(&engine->ecs, OPX_PHASE_UPDATE, engine->deltaTime);
        }
        stats->update = ms_since(t);

        t = glfwGetTime();
        const float step = engine->config.fixedTimestep > 0.0f ? engine->config.fixedTimestep : 1.0f / 60.0f;
        int steps = opxium_fixed_steps(&engine->fixedAccumulator, engine->deltaTime, step, OPX_MAX_FIXED_STEPS);
        for (int i = 0; i < steps; i++) {
            if (engine->fixedUpdateFn) engine->fixedUpdateFn(engine, step, engine->fixedUpdateUserData);
            opx_world_run_systems(&engine->ecs, OPX_PHASE_FIXED_UPDATE, step);
            opx_physics_step(&engine->physics, step);
        }
        stats->fixed = ms_since(t);
        stats->fixedSteps = steps;
        if (engine->listenerFollowsCamera && engine->camera.viewW > 0.0f)
            opx_audio_set_listener(engine->audio, opx_listener_from_camera(&engine->camera));
        draw_frame(engine);
        wait_for_next_frame(engine);
    }

    // Wait for device to finish before cleanup
    vkDeviceWaitIdle(engine->device);

    printf("[Opxium] Exiting main loop\n");
}

void opxium_engine_set_update_callback(OpxiumEngine* engine, OpxiumUpdateFn fn, void* userData) {
    engine->updateFn = fn;
    engine->updateUserData = userData;
}

void opxium_engine_set_fixed_update_callback(OpxiumEngine* engine, OpxiumUpdateFn fn, void* userData) {
    engine->fixedUpdateFn = fn;
    engine->fixedUpdateUserData = userData;
}

int opxium_fixed_steps(float* accumulator, float frameDt, float step, int maxSteps) {
    if (step <= 0.0f || maxSteps <= 0) return 0;
    *accumulator += frameDt;

    int steps = 0;
    while (*accumulator >= step && steps < maxSteps) {
        *accumulator -= step;
        steps++;
    }
    if (*accumulator >= step) *accumulator = 0.0f; // too far behind: drop the backlog
    return steps;
}

void opxium_engine_set_draw_callback(OpxiumEngine* engine, OpxiumDrawFn fn, void* userData) {
    engine->drawFn = fn;
    engine->drawUserData = userData;
}

void opxium_engine_set_ui_callback(OpxiumEngine* engine, OpxiumUIFn fn, void* userData) {
    engine->uiFn = fn;
    engine->uiUserData = userData;
}

static float srgb_byte_to_linear(uint8_t v) {
    float c = (float)v / 255.0f;
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

void opxium_engine_set_clear_color(OpxiumEngine* engine, uint8_t r, uint8_t g, uint8_t b) {
    // The clear value is written as-is, so on an sRGB swapchain it has to be linear
    bool srgb = engine->swapchain.imageFormat == VK_FORMAT_B8G8R8A8_SRGB ||
                engine->swapchain.imageFormat == VK_FORMAT_R8G8B8A8_SRGB;
    engine->clearColor[0] = srgb ? srgb_byte_to_linear(r) : (float)r / 255.0f;
    engine->clearColor[1] = srgb ? srgb_byte_to_linear(g) : (float)g / 255.0f;
    engine->clearColor[2] = srgb ? srgb_byte_to_linear(b) : (float)b / 255.0f;
    engine->clearColor[3] = 1.0f;
}

void opxium_engine_set_fullscreen(OpxiumEngine* engine, bool fullscreen) {
    opxium_window_set_fullscreen(&engine->window, fullscreen);
}

bool opxium_engine_is_fullscreen(const OpxiumEngine* engine) {
    return engine->window.fullscreen;
}

void opxium_engine_request_quit(OpxiumEngine* engine) {
    engine->isRunning = false;
}

void opxium_engine_shutdown(OpxiumEngine* engine) {
    if (!engine->isInitialized) {
        return;
    }

    printf("[Opxium] Shutting down engine...\n");
    engine->window.onRefresh = NULL;

    if (engine->uiReady) {
        opx_clay_ui_destroy(&engine->clayUi);
        opx_uirender_destroy(&engine->uiRenderer);
        engine->uiReady = false;
    }
    if (engine->sceneLoaded) {
        opx_scene_free(&engine->scene, &engine->ecs);
        engine->sceneLoaded = false;
    }
    opx_screen_destroy(engine);
    if (engine->spritesReady) {
        opx_sprites_destroy(&engine->sprites);
        engine->spritesReady = false;
    }
    opx_screenshot_destroy(&screenshot, engine->device);
    opx_assets_free(engine);
    opx_audio_destroy(engine->audio);
    opx_world_destroy(&engine->ecs);
    opx_events_free(&engine->events);
    opx_debug_free(engine);
    opx_editor_free(engine);
    opx_jobs_stop();
    opx_replay_stop(engine);
    opx_physics_destroy(&engine->physics);

    // Destroy in reverse order of creation
    for (int i = 0; i < MAX_FRAMES_IN_FLIGHT; i++) {
        vkDestroySemaphore(engine->device, engine->renderFinishedSemaphores[i], NULL);
        vkDestroySemaphore(engine->device, engine->imageAvailableSemaphores[i], NULL);
        vkDestroyFence(engine->device, engine->inFlightFences[i], NULL);
    }
    opxium_renderer_destroy(engine->device, &engine->renderer);
    opxium_swapchain_destroy(engine->device, &engine->swapchain);
    opxium_destroy_logical_device(engine->device);
    opxium_surface_destroy(engine->instance, engine->surface);
    opxium_instance_destroy(engine->instance);
    opxium_window_destroy(&engine->window);

    engine->isInitialized = false;
    engine->isRunning = false;

    printf("[Opxium] Engine shutdown complete\n");
}

int opx_game_run(const OPXGame* game) {
    OpxiumEngine* engine = calloc(1, sizeof(OpxiumEngine));
    if (!engine) return EXIT_FAILURE;

    // A game's printf shows at once, also when `make live` pipes it. Windows has no line buffering
#ifdef _WIN32
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
#else
    setvbuf(stdout, NULL, _IOLBF, BUFSIZ);
#endif

    OpxiumConfig config = opxium_default_config();   // config/game.json changes what it wants to
    config.projectRoot = ".";
    if (opxium_engine_init(engine, &config) != OPXIUM_SUCCESS) {
        fprintf(stderr, "[Opxium] Could not start. The messages above say why; `make doctor` checks your setup\n");
        // A box that waits for a click would hold up a run nobody watches (tests, CI) for ever
        bool watched = !getenv("CI") && !getenv("OPXIUM_SCREENSHOT");
        if (engine->project.shared && watched)
            opx_platform_alert(engine->project.title, "The game could not start because nothing on this computer can draw "
                                                      "with Vulkan. Installing the newest graphics driver usually helps.");
        free(engine);
        return EXIT_FAILURE;
    }
    opxium_engine_set_update_callback(engine, game->update, game->data);
    opxium_engine_set_fixed_update_callback(engine, game->fixedUpdate, game->data);
    opxium_engine_set_draw_callback(engine, game->draw, game->data);
    opxium_engine_set_ui_callback(engine, game->ui, game->data);

    bool ok = !game->start || game->start(engine, game->data);
    if (!ok) fprintf(stderr, "[Opxium] The game's start function returned false; stopping\n");
    if (ok) opxium_engine_run(engine);
    if (game->stop) game->stop(engine, game->data);

    const int exitCode = engine->exitCode;
    opxium_engine_shutdown(engine);
    free(engine);
    return ok && exitCode == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
