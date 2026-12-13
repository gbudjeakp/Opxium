#ifndef OPXIUM_WINDOW_H
#define OPXIUM_WINDOW_H

#include "types.h"

#define OPX_TYPED_MAX 32   // characters remembered between two frames

struct OpxiumWindow {
    GLFWwindow* handle;
    int width;
    int height;
    const char* title;
    bool framebufferResized;

    // Typing and scrolling since the last frame; collected by opx_input_update
    uint32_t typed[OPX_TYPED_MAX];  // Unicode characters; 8, 13 and 27 are Backspace, Enter and Escape
    int      typedCount;
    float    scroll;

    // Fullscreen: where to put the window back
    bool fullscreen;
    int  savedX, savedY, savedW, savedH;

    // Called while the user drags the window edge, when the normal loop is paused by the system
    void (*onRefresh)(void* userData);
    void* refreshUserData;
};

OpxiumResult opxium_window_create(OpxiumWindow* window, int width, int height, const char* title);
void opxium_window_destroy(OpxiumWindow* window);
bool opxium_window_should_close(OpxiumWindow* window);
void opxium_window_poll_events(void);
void opxium_window_set_fullscreen(OpxiumWindow* window, bool fullscreen);
void opxium_window_get_framebuffer_size(OpxiumWindow* window, int* width, int* height);
const char** opxium_window_get_required_extensions(uint32_t* count);

#endif // OPXIUM_WINDOW_H
