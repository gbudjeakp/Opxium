---
title: UI (Clay)
nav_order: 5
---

# UI

The UI is built with [Clay](https://github.com/nicbarker/clay), a single-header layout library. Clay computes positions and sizes and emits render commands; Opxium draws them through the [UI renderer](renderer#ui-renderer).

## Files

- `vendor/clay.h`: Clay. `CLAY_IMPLEMENTATION` is defined in exactly one file, `src/ui/clay_ui.c`.
- `src/ui/clay_ui.c` and `include/opxium/clay_ui.h`: Opxium's integration and the demo layout.
- `src/ui/ui.c`: an older custom immediate-mode UI. It is compiled but no longer used by the engine.

## Per-frame flow

```c
opx_uirender_begin(&renderer, frame, w, h);
OPXClayUIEvents ev = opx_clay_ui_frame(&ui, &input, w, h, dt);
```

Inside `opx_clay_ui_frame`:

1. Tell Clay the layout size and pointer state.
2. Handle interaction using **last frame's layout** (`Clay_PointerOver`, `Clay_GetElementData`).
3. `Clay_BeginLayout`, declare elements with `CLAY(...)` and `CLAY_TEXT(...)`, `Clay_EndLayout`.
4. Convert the returned commands: rectangle, border (four rectangles) and text. Other command types are ignored.

## Text measurement

Clay needs text sizes before drawing. `measure_text` in `clay_ui.c` uses the baked glyph advances from the renderer, so measured and drawn widths agree. Line height is `fontSize * 1.25`.

## Writing a layout

```c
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
```

Colors are 0 to 255 per channel. Dynamic text must live in memory that survives until the frame is drawn; the demo keeps its strings in `OPXClayUI`.

## Input

`update_ui` in `engine.c` reads the cursor and left mouse button from GLFW each frame and derives `mouseClicked` and `mouseReleased` edges. Keyboard and text input are not wired up yet.

## Demo panel

Shows the title, FPS, a **Play Sound** button (plays the generated tone) and a **Volume** slider (sets master volume). It exists to prove the pipeline end to end and is meant to be replaced by game UI.
