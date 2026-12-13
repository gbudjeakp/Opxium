#include "opxium/window.h"
#include <stdio.h>

static void framebuffer_resize_callback(GLFWwindow* handle, int width, int height) {
    OpxiumWindow* window = (OpxiumWindow*)glfwGetWindowUserPointer(handle);
    if (window) {
        window->framebufferResized = true;
        window->width = width;
        window->height = height;
    }
}

static void add_typed(GLFWwindow* handle, uint32_t code) {
    OpxiumWindow* window = (OpxiumWindow*)glfwGetWindowUserPointer(handle);
    if (window && window->typedCount < OPX_TYPED_MAX) window->typed[window->typedCount++] = code;
}

static void char_callback(GLFWwindow* handle, unsigned int codepoint) { add_typed(handle, codepoint); }

// Editing keys join the typed characters so their order is kept. Unlike reading the key state,
// this also repeats while the key is held.
static void key_callback(GLFWwindow* handle, int key, int scancode, int action, int mods) {
    (void)scancode; (void)mods;
    if (action == GLFW_RELEASE) return;
    if (key == GLFW_KEY_BACKSPACE) add_typed(handle, 8);
    else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) add_typed(handle, 13);
    else if (key == GLFW_KEY_ESCAPE) add_typed(handle, 27);
}

static void scroll_callback(GLFWwindow* handle, double dx, double dy) {
    (void)dx;
    OpxiumWindow* window = (OpxiumWindow*)glfwGetWindowUserPointer(handle);
    if (window) window->scroll += (float)dy;
}

static void refresh_callback(GLFWwindow* handle) {
    OpxiumWindow* window = (OpxiumWindow*)glfwGetWindowUserPointer(handle);
    if (window && window->onRefresh) window->onRefresh(window->refreshUserData);
}

OpxiumResult opxium_window_create(OpxiumWindow* window, int width, int height, const char* title) {
    if (!glfwInit()) {
        fprintf(stderr, "[Opxium] Failed to initialize GLFW\n");
        return OPXIUM_ERROR_WINDOW_FAILED;
    }

    // Don't create OpenGL context - we're using Vulkan
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);

    window->handle = glfwCreateWindow(width, height, title, NULL, NULL);
    if (!window->handle) {
        fprintf(stderr, "[Opxium] Failed to create GLFW window\n");
        glfwTerminate();
        return OPXIUM_ERROR_WINDOW_FAILED;
    }

    window->width = width;
    window->height = height;
    window->title = title;
    window->framebufferResized = false;

    // Set up user pointer for callbacks
    glfwSetWindowUserPointer(window->handle, window);
    glfwSetFramebufferSizeCallback(window->handle, framebuffer_resize_callback);
    glfwSetCharCallback(window->handle, char_callback);
    glfwSetKeyCallback(window->handle, key_callback);
    glfwSetScrollCallback(window->handle, scroll_callback);
    glfwSetWindowRefreshCallback(window->handle, refresh_callback);

    printf("[Opxium] Window created: %dx%d\n", width, height);
    return OPXIUM_SUCCESS;
}

void opxium_window_destroy(OpxiumWindow* window) {
    if (window->handle) {
        glfwDestroyWindow(window->handle);
        window->handle = NULL;
    }
    glfwTerminate();
    printf("[Opxium] Window destroyed\n");
}

bool opxium_window_should_close(OpxiumWindow* window) {
    return glfwWindowShouldClose(window->handle);
}

void opxium_window_poll_events(void) {
    glfwPollEvents();
}

void opxium_window_set_fullscreen(OpxiumWindow* window, bool fullscreen) {
    if (!window->handle || window->fullscreen == fullscreen) return;
    if (fullscreen) {
        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = monitor ? glfwGetVideoMode(monitor) : NULL;
        if (!mode) {
            fprintf(stderr, "[Opxium] No monitor found; staying in a window\n");
            return;
        }
        glfwGetWindowPos(window->handle, &window->savedX, &window->savedY);
        glfwGetWindowSize(window->handle, &window->savedW, &window->savedH);
        glfwSetWindowMonitor(window->handle, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
    } else {
        glfwSetWindowMonitor(window->handle, NULL, window->savedX, window->savedY, window->savedW, window->savedH, 0);
    }
    window->fullscreen = fullscreen;
}

void opxium_window_get_framebuffer_size(OpxiumWindow* window, int* width, int* height) {
    glfwGetFramebufferSize(window->handle, width, height);
}

const char** opxium_window_get_required_extensions(uint32_t* count) {
    return glfwGetRequiredInstanceExtensions(count);
}
