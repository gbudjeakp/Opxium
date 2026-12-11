---
title: UI (Clay)
nav_order: 7
---

# UI

The UI is built with [Clay](https://github.com/nicbarker/clay), a single-header layout library. Clay computes positions and sizes and emits render commands; Opxium draws them through the [UI renderer](renderer#ui-renderer).

**Game UI lives in the project's `ui/` folder.** The engine only provides the plumbing and calls your function every frame.

## Files

- `vendor/clay.h`: Clay. `CLAY_IMPLEMENTATION` is defined in exactly one engine file, `src/ui/clay_ui.c`. Game code just `#include <clay.h>`.
- `src/ui/clay_ui.c` and `include/opxium/clay_ui.h`: engine plumbing (memory, text measurement, drawing).
- `<project>/ui/*.c`: your layouts. See `examples/demo/ui/hud.c`.
- `src/ui/ui.c`: an older custom immediate-mode UI. It is compiled but no longer used by the engine.

## Per-frame flow

Register one UI callback after init:

```c
opxium_engine_set_ui_callback(&engine, hud_draw, &myState);
```

Each frame the engine does:

1. Sets Clay's layout size and pointer state and calls `Clay_BeginLayout`.
2. Calls `hud_draw(engine, input, dt, userData)`. Declare elements with `CLAY(...)` and `CLAY_TEXT(...)` here.
3. Calls `Clay_EndLayout` and draws the returned commands: rectangle, border (four rectangles) and text. Other command types are ignored.

Inside the callback, handle interaction using **last frame's layout** (`Clay_PointerOver`, `Clay_GetElementData`) before declaring elements. `input->mouseClicked` is true on the frame the left button goes down.

## Text measurement

Clay needs text sizes before drawing. `measure_text` in `clay_ui.c` uses the baked glyph advances from the renderer, so measured and drawn widths agree. Line height is `fontSize * 1.25`. Only the engine's default font is available for now; fonts in `assets/fonts/` are not loaded yet.

## Writing a layout

```c
void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData) {
    CLAY(CLAY_ID("Panel"), {
        .layout = {
            .sizing = {CLAY_SIZING_FIXED(300), CLAY_SIZING_FIT(0)},
            .padding = CLAY_PADDING_ALL(20),
            .childGap = 14,
            .layoutDirection = CLAY_TOP_TO_BOTTOM,
        },
        .backgroundColor = {30, 30, 46, 235},
    }) {
        CLAY_TEXT(CLAY_STRING("Hello"),
                  CLAY_TEXT_CONFIG({.fontSize = 18, .textColor = {205, 214, 244, 255}}));
    }
}
```

Colors are 0 to 255 per channel. Dynamic text must live in memory that survives until the frame is drawn (use a `static` buffer or state that outlives the call).

## Pointer input

The engine reads the cursor and left mouse button from GLFW each frame and passes `OPXUIInput` (position, down, clicked, released) to your callback. For keyboard and gamepad use [input actions](input).

## Demo panel

`examples/demo/ui/hud.c` shows the title, FPS, a **Play Sound** button and a **Volume** slider. It exists to prove the pipeline end to end.
