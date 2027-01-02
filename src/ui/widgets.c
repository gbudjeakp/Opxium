#include "widgets_internal.h"
#include "opxium/richtext.h"
#include "opxium/access.h"
#include "opxium/story.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

// Ready-made controls on top of Clay. Clay works out where everything goes at the end of the frame,
// so a control asks about the mouse with where it was last frame: that is what Clay_PointerOver
// does, and it is a frame nobody can see.

#define ARENA_SIZE   (64 * 1024)   // the frame's text
#define MAX_SLOTS 256   // controls a frame whose place the keys know
#define MAX_DEPTH    64
#define MAX_PANELS   64
#define MAX_TOASTS   6
#define MAX_COLUMNS  16
#define TOAST_TIME   2.8f
#define TOAST_FADE   0.4f
#define BIG(size) ((size) * opx_access()->textScale)   // grows with the player's text size

typedef struct {
    int     close;
    bool    dialog;
    bool    row;     // side by side: controls keep their own width instead of filling the column
    uint32_t scroll;  // the scrolling list it is in, 0 for none
    int16_t z;       // of the floating box it is in, so things floated inside it are drawn over it
} Block;

static struct {
    char       arena[ARENA_SIZE];
    size_t     used;

    OPXUIInput in;
    OPXInput*  keyboard;
    OPXClayUI* ui;
    float      width, height, dt;

    Block      blocks[MAX_DEPTH];
    int        depth, inDialog;
    bool       dialogNow, dialogBefore;

    uint32_t   pressed, dragging;   // the control the mouse went down on, and a slider being dragged
    uint32_t   lastId;
    bool       lastHovered;
    float      nextWidth;

    int        focus, slots, slotsBefore;   // which control the keys have chosen, of how many
    struct { uint32_t id; bool sides; } slot[MAX_SLOTS];   // `sides`: left and right change its value
    bool       reveal;                       // the keys have moved: scroll to what they chose
    bool       keysInUse;                    // the keys were used more recently than the mouse
    bool       keysEverywhere;               // see opx_ui_keys
    bool       accept, left, right;
    float      mouseX, mouseY;

    uint32_t   panels[MAX_PANELS], panelsBefore[MAX_PANELS];
    int        panelCount, panelCountBefore;
    bool       overControl;

    uint32_t   said;                         // the control whose words were last said aloud
    bool       sayNext;
    uint32_t   typing;                       // the text field being typed into
    float      time;

    struct { char text[160]; float left; } toasts[MAX_TOASTS];
    int        toastCount;

    bool       disabled;                     // see opx_ui_enabled
    bool       backTaken;                    // a menu went back this frame already
    struct { int columns, cell, row; float widths[MAX_COLUMNS]; bool rowOpen; } table;
} W;

static OPXUITheme theme;
static bool       themeSet;

// ── Colours and theme ─────────────────────────────────────────────────────────

Clay_Color opx_ui_mix(Clay_Color a, Clay_Color b, float t) {
    return (Clay_Color){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

Clay_Color opx_ui_fade(Clay_Color c, float alpha) { c.a *= opx_clamp01(alpha); return c; }

OPXUITheme opx_ui_theme_dark(void) {
    return (OPXUITheme){
        .text = OPX_UI_HEX(0xECEFF6), .textMuted = OPX_UI_HEX(0x9AA3B8), .textOnAccent = OPX_UI_HEX(0x0B1020),
        .panel = OPX_UI_RGBA(22, 26, 38, 240), .panelBorder = OPX_UI_HEX(0x2E3550), .backdrop = OPX_UI_RGBA(6, 8, 14, 150),
        .control = OPX_UI_HEX(0x2A3148), .controlHover = OPX_UI_HEX(0x363F5C), .controlPressed = OPX_UI_HEX(0x222839),
        .accent = OPX_UI_HEX(0x5EC8F2), .accentHover = OPX_UI_HEX(0x86D8F7),
        .danger = OPX_UI_HEX(0xE5484D), .success = OPX_UI_HEX(0x46C37B), .warning = OPX_UI_HEX(0xF2B53C),
        .focus = OPX_UI_HEX(0xFFD166),
        .textSize = 18, .titleSize = 26, .smallSize = 14,
        .radius = 8, .padding = 16, .gap = 10, .controlHeight = 36, .controlWidth = 220, .borderWidth = 1, .margin = 16,
    };
}

OPXUITheme opx_ui_theme_light(void) {
    OPXUITheme t = opx_ui_theme_dark();
    t.text = OPX_UI_HEX(0x1B2030);   t.textMuted = OPX_UI_HEX(0x5B6478); t.textOnAccent = OPX_UI_HEX(0xFFFFFF);
    t.panel = OPX_UI_RGBA(250, 251, 253, 245); t.panelBorder = OPX_UI_HEX(0xD5DAE5); t.backdrop = OPX_UI_RGBA(20, 24, 36, 90);
    t.control = OPX_UI_HEX(0xE6EAF2); t.controlHover = OPX_UI_HEX(0xD9DFEA); t.controlPressed = OPX_UI_HEX(0xC9D0DE);
    t.accent = OPX_UI_HEX(0x2F6FEB); t.accentHover = OPX_UI_HEX(0x4C85F0);
    t.focus = OPX_UI_HEX(0xF08C00);
    return t;
}

OPXUITheme* opx_ui_theme(void) {
    if (!themeSet) { theme = opx_ui_theme_dark(); themeSet = true; }
    return &theme;
}

// ── Frame ─────────────────────────────────────────────────────────────────────

// The control the keys go to from the one they are on: the nearest that way on the screen, as it was laid
// out last frame. Past the last one up or down it starts again at the other end.
static int next_slot(int dx, int dy) {
    const int count = W.slotsBefore < MAX_SLOTS ? W.slotsBefore : MAX_SLOTS;
    const int round = dy ? (W.focus + dy + W.slotsBefore) % W.slotsBefore : W.focus;
    if (W.focus >= count) return round;
    const Clay_ElementData here = Clay_GetElementData((Clay_ElementId){.id = W.slot[W.focus].id});
    if (!here.found) return round;
    const Clay_BoundingBox a = here.boundingBox;
    int best = -1, last = -1;
    float bestScore = 0, lastAt = 0;
    for (int i = 0; i < count; i++) {
        const Clay_ElementData there = Clay_GetElementData((Clay_ElementId){.id = W.slot[i].id});
        if (i == W.focus || !there.found) continue;
        const Clay_BoundingBox b = there.boundingBox;
        // Along: how far it is that way. Across: how far to the side, 0 if they overlap.
        float along, across, off;
        if (dy) {
            along  = dy > 0 ? b.y - (a.y + a.height) : a.y - (b.y + b.height);
            across = fmaxf(fmaxf(b.x - (a.x + a.width), a.x - (b.x + b.width)), 0);
            off    = fabsf(b.x + b.width * 0.5f - a.x - a.width * 0.5f);
            if (last < 0 || (float)dy * b.y < lastAt) { last = i; lastAt = (float)dy * b.y; }
        } else {
            along  = dx > 0 ? b.x - (a.x + a.width) : a.x - (b.x + b.width);
            across = fmaxf(fmaxf(b.y - (a.y + a.height), a.y - (b.y + b.height)), 0);
            off    = fabsf(b.y + b.height * 0.5f - a.y - a.height * 0.5f);
            if (across > 0) continue;   // beside means in the same row
        }
        if (along < -1.0f) continue;
        const float score = along + across * 2.0f + off * 0.01f;
        if (best < 0 || score < bestScore) { best = i; bestScore = score; }
    }
    if (best >= 0) return best;
    return dy && last >= 0 && (float)dy * a.y > lastAt ? last : W.focus;
}

void opx_widgets_begin(const OPXUIInput* input, OPXInput* keyboard, OPXClayUI* ui, float width, float height, float dt) {
    opx_richtext_frame();
    opx_ui_theme();
    W.used = 0;
    W.in = *input;
    W.keyboard = keyboard;
    W.ui = ui;
    W.width = width;
    W.height = height;
    W.dt = dt;
    W.time += dt;
    W.depth = W.inDialog = 0;
    W.dialogBefore = W.dialogNow;
    W.dialogNow = false;
    W.lastId = 0;
    W.lastHovered = false;
    W.nextWidth = 0;
    W.overControl = false;
    memcpy(W.panelsBefore, W.panels, sizeof(W.panels));
    W.panelCountBefore = W.panelCount;
    W.panelCount = 0;
    W.disabled = false;
    W.backTaken = false;
    W.table.columns = 0;

    if (!input->mouseDown && !input->mouseReleased) W.pressed = 0;
    if (!input->mouseDown) W.dragging = 0;

    // The keys move the highlight; moving the mouse hides it again
    W.slotsBefore = W.slots;
    W.slots = 0;
    if (input->mouseX != W.mouseX || input->mouseY != W.mouseY || input->mouseClicked) W.keysInUse = false;
    W.mouseX = input->mouseX;
    W.mouseY = input->mouseY;
    if (!W.keysEverywhere && !W.dialogBefore) {   // the keys are the game's
        W.keysInUse = W.accept = W.left = W.right = false;
        return;
    }
    if (input->navUp || input->navDown) {
        if (W.keysInUse && W.slotsBefore > 0) W.focus = next_slot(0, input->navDown ? 1 : -1);
        W.keysInUse = W.reveal = true;
    }
    if (W.slotsBefore > 0 && W.focus >= W.slotsBefore) W.focus = W.slotsBefore - 1;
    // Left and right change a slider; from anything else they go to what is beside it
    const bool aside = W.keysInUse && (input->navLeft || input->navRight) && W.focus < MAX_SLOTS && W.slotsBefore > 0 && !W.slot[W.focus].sides;
    if (aside) {
        W.focus = next_slot(input->navRight ? 1 : -1, 0);
        W.reveal = true;
    }
    W.accept = W.keysInUse && input->navAccept;
    W.left   = W.keysInUse && input->navLeft && !aside;
    W.right  = W.keysInUse && input->navRight && !aside;
    if (input->navLeft || input->navRight || input->navAccept) W.keysInUse = W.keysInUse || W.slotsBefore > 0;
}

// ── For the other files of controls ──────────────────────────────────────────

OPXClayUI*  opx_widgets_ui(void) { return W.ui; }
OPXInput*   opx_widgets_input(void) { return W.keyboard; }
float       opx_widgets_screen(void) { return W.width; }
float       opx_widgets_time(void) { return W.time; }

float opx_widgets_take_width(void) {
    const float w = W.nextWidth;
    W.nextWidth = 0;
    return w;
}

// ── Text ──────────────────────────────────────────────────────────────────────

static Clay_String store(const char* text, int length) {
    if (length < 0) length = 0;
    if (W.used + (size_t)length + 1 > ARENA_SIZE) return (Clay_String){.length = 0, .chars = ""};
    char* at = W.arena + W.used;
    memcpy(at, text, (size_t)length);
    at[length] = '\0';
    W.used += (size_t)length + 1;
    return (Clay_String){.length = length, .chars = at};
}

static Clay_String store_format(const char* format, va_list args) {
    char buffer[1024];
    int n = vsnprintf(buffer, sizeof(buffer), format ? format : "", args);
    if (n < 0) n = 0;
    if (n >= (int)sizeof(buffer)) n = (int)sizeof(buffer) - 1;
    return store(buffer, n);
}

Clay_String opx_widgets_store(const char* text, int length) { return store(text, length); }

Clay_String opx_ui_string(const char* format, ...) {
    va_list args;
    va_start(args, format);
    Clay_String s = store_format(format, args);
    va_end(args);
    return s;
}

// What is shown of a label: the words before any ##
static Clay_String shown(Clay_String label) {
    for (int i = 0; i + 1 < label.length; i++)
        if (label.chars[i] == '#' && label.chars[i + 1] == '#') return (Clay_String){.length = i, .chars = label.chars};
    return label;
}

static void text_element(Clay_String s, uint16_t size, Clay_Color color, uint16_t font) {
    if (W.sayNext && s.length > 1) {   // the words of what the keys have just chosen
        opx_access_say(s.chars);
        W.sayNext = false;
    }
    size = (uint16_t)((float)size * opx_access()->textScale + 0.5f);
    Clay__OpenTextElement(s, (Clay_TextElementConfig){.fontId = font, .fontSize = size, .textColor = color,
                                                      .textAlignment = theme.rightToLeft ? CLAY_TEXT_ALIGN_RIGHT : CLAY_TEXT_ALIGN_LEFT});
}

void opx_ui_label(const char* text, uint16_t size, Clay_Color color, uint16_t font) {
    text_element(store(text, (int)strlen(text)), size, color, font);
}

#define FORMATTED(s) va_list args; va_start(args, format); Clay_String s = store_format(format, args); va_end(args)

void opx_ui_text(const char* format, ...) {
    FORMATTED(s);
    text_element(s, theme.textSize, theme.text, theme.font);
}

void opx_ui_title(const char* format, ...) {
    FORMATTED(s);
    text_element(s, theme.titleSize, theme.text, theme.titleFont);
}

void opx_ui_small(const char* format, ...) {
    FORMATTED(s);
    text_element(s, theme.smallSize, theme.textMuted, theme.font);
}

void opx_ui_text_colored(Clay_Color color, const char* format, ...) {
    FORMATTED(s);
    text_element(s, theme.textSize, color, theme.font);
}

// ── Building blocks ───────────────────────────────────────────────────────────

static void open_with(Clay_ElementId id, Clay_ElementDeclaration d) {
    Clay__OpenElementWithId(id);
    Clay__ConfigureOpenElement(d);
}

static void open_auto(Clay_ElementDeclaration d) {
    Clay__OpenElement();
    Clay__ConfigureOpenElement(d);
}

static const Block* top_block(void) {
    return W.depth > 0 && W.depth <= MAX_DEPTH ? &W.blocks[W.depth - 1] : NULL;
}

static int16_t current_z(void) {
    const Block* b = top_block();
    return b ? b->z : 0;
}

static void push_block(int close, bool dialog, bool row, int16_t z) {
    const Block* in = top_block();
    if (W.depth < MAX_DEPTH) W.blocks[W.depth] = (Block){.close = close, .dialog = dialog, .row = row, .scroll = in && !dialog ? in->scroll : 0, .z = z};
    W.depth++;
}

void opx_ui_end(void) {
    if (W.depth <= 0) return;
    W.depth--;
    if (W.depth >= MAX_DEPTH) return;
    Block b = W.blocks[W.depth];
    for (int i = 0; i < b.close; i++) Clay__CloseElement();
    if (b.dialog) W.inDialog--;
}

static void remember_panel(void) {
    if (W.panelCount < MAX_PANELS) W.panels[W.panelCount++] = Clay_GetOpenElementId();
}

static Clay_CornerRadius corners(float r) { return (Clay_CornerRadius){r, r, r, r}; }

static Clay_BorderElementConfig outline(Clay_Color color, float width) {
    uint16_t w = (uint16_t)(width + 0.5f);
    return (Clay_BorderElementConfig){.color = color, .width = {w, w, w, w, 0}};
}

static Clay_ElementDeclaration column_of(uint16_t gap) {
    return (Clay_ElementDeclaration){.layout = {.layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = gap,
                                                .childAlignment = {.x = theme.rightToLeft ? CLAY_ALIGN_X_RIGHT : CLAY_ALIGN_X_LEFT}}};
}

static Clay_ElementDeclaration panel_look(void) {
    Clay_ElementDeclaration d = column_of(theme.gap);
    d.layout.padding = CLAY_PADDING_ALL(theme.padding);
    d.backgroundColor = theme.panel;
    d.cornerRadius = corners(theme.radius * 1.5f);
    d.border = outline(theme.panelBorder, theme.borderWidth);
    return d;
}

static const struct { Clay_FloatingAttachPointType point; float x, y; Clay_ChildAlignment align; } ANCHORS[] = {
    {CLAY_ATTACH_POINT_LEFT_TOP,      1,  1, {CLAY_ALIGN_X_LEFT,   CLAY_ALIGN_Y_TOP}},
    {CLAY_ATTACH_POINT_CENTER_TOP,    0,  1, {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_TOP}},
    {CLAY_ATTACH_POINT_RIGHT_TOP,    -1,  1, {CLAY_ALIGN_X_RIGHT,  CLAY_ALIGN_Y_TOP}},
    {CLAY_ATTACH_POINT_LEFT_CENTER,   1,  0, {CLAY_ALIGN_X_LEFT,   CLAY_ALIGN_Y_CENTER}},
    {CLAY_ATTACH_POINT_CENTER_CENTER, 0,  0, {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
    {CLAY_ATTACH_POINT_RIGHT_CENTER, -1,  0, {CLAY_ALIGN_X_RIGHT,  CLAY_ALIGN_Y_CENTER}},
    {CLAY_ATTACH_POINT_LEFT_BOTTOM,   1, -1, {CLAY_ALIGN_X_LEFT,   CLAY_ALIGN_Y_BOTTOM}},
    {CLAY_ATTACH_POINT_CENTER_BOTTOM, 0, -1, {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_BOTTOM}},
    {CLAY_ATTACH_POINT_RIGHT_BOTTOM, -1, -1, {CLAY_ALIGN_X_RIGHT,  CLAY_ALIGN_Y_BOTTOM}},
};

static Clay_FloatingElementConfig anchored(OPXUIAnchor anchor, int16_t z, bool capture) {
    int a = (unsigned)anchor <= OPX_UI_BOTTOM_RIGHT ? (int)anchor : 0;
    return (Clay_FloatingElementConfig){
        .offset = {ANCHORS[a].x * theme.margin, ANCHORS[a].y * theme.margin},
        .zIndex = z,
        .attachPoints = {ANCHORS[a].point, ANCHORS[a].point},
        .pointerCaptureMode = capture ? CLAY_POINTER_CAPTURE_MODE_CAPTURE : CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH,
        .attachTo = CLAY_ATTACH_TO_ROOT,
    };
}

void opx_ui_screen_begin(OPXUIAnchor anchor) {
    Clay_ElementDeclaration d = column_of(theme.gap);
    d.floating = anchored(anchor, 10, false);
    d.layout.childAlignment.x = ANCHORS[(unsigned)anchor <= OPX_UI_BOTTOM_RIGHT ? anchor : 0].align.x;
    open_auto(d);
    push_block(1, false, false, 10);
}

void opx_ui_screen_panel_begin(OPXUIAnchor anchor) {
    Clay_ElementDeclaration d = panel_look();
    d.floating = anchored(anchor, 10, true);
    open_auto(d);
    remember_panel();
    push_block(1, false, false, 10);
}

void opx_ui_panel_begin(void) {
    open_auto(panel_look());
    remember_panel();
    push_block(1, false, false, current_z());
}

void opx_ui_row_begin(void) {
    open_auto((Clay_ElementDeclaration){.layout = {.childGap = theme.gap, .childAlignment = {.y = CLAY_ALIGN_Y_CENTER}}});
    push_block(1, false, true, current_z());
}

void opx_ui_column_begin(void) {
    open_auto(column_of(theme.gap));
    push_block(1, false, false, current_z());
}

void opx_ui_dialog_begin(const char* title) {
    open_auto((Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_FIXED(W.width), CLAY_SIZING_FIXED(W.height)},
                   .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = theme.backdrop,
        .floating = {.zIndex = 100, .attachTo = CLAY_ATTACH_TO_ROOT, .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_CAPTURE},
    });
    Clay_ElementDeclaration d = panel_look();
    d.layout.padding = CLAY_PADDING_ALL((uint16_t)(theme.padding + 8));
    d.layout.childGap = (uint16_t)(theme.gap + 2);
    d.layout.sizing.width = CLAY_SIZING_FIT((float)theme.controlWidth + 2.0f * theme.padding, W.width - 2.0f * theme.margin);
    open_auto(d);
    remember_panel();
    if (title && *title) text_element(store(title, (int)strlen(title)), theme.titleSize, theme.text, theme.titleFont);
    W.inDialog++;
    W.dialogNow = true;
    push_block(2, true, false, 100);
}

void opx_ui_scroll_begin(float height) {
    Clay__OpenElement();
    Clay_ElementDeclaration d = column_of(theme.gap);
    d.layout.sizing = (Clay_Sizing){CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(height)};
    d.clip = (Clay_ClipElementConfig){.vertical = true, .childOffset = Clay_GetScrollOffset()};
    Clay__ConfigureOpenElement(d);
    push_block(1, false, false, current_z());
    if (W.depth <= MAX_DEPTH) W.blocks[W.depth - 1].scroll = Clay_GetOpenElementId();
}

void opx_ui_scroll_to(Clay_ElementId list, Clay_ElementId item) {
    Clay_ScrollContainerData scroll = Clay_GetScrollContainerData(list);
    const Clay_ElementData box = Clay_GetElementData(list), it = Clay_GetElementData(item);
    if (!scroll.found || !scroll.scrollPosition || !box.found || !it.found) return;
    const Clay_BoundingBox a = box.boundingBox, b = it.boundingBox;
    const float gap = 4.0f;
    if (b.y < a.y + gap) scroll.scrollPosition->y += a.y + gap - b.y;
    else if (b.y + b.height > a.y + a.height - gap) scroll.scrollPosition->y -= b.y + b.height - (a.y + a.height - gap);
    if (b.x < a.x) scroll.scrollPosition->x += a.x - b.x;
    else if (b.x + b.width > a.x + a.width) scroll.scrollPosition->x -= b.x + b.width - (a.x + a.width);
}

void opx_ui_scroll_here(void) {
    const Block* b = top_block();
    if (b && b->scroll && W.lastId) opx_ui_scroll_to((Clay_ElementId){.id = b->scroll}, (Clay_ElementId){.id = W.lastId});
}

// ── What controls share ───────────────────────────────────────────────────────

static Clay_ElementId id_of(Clay_String label, uint32_t part) {
    return Clay__HashStringWithOffset(label, part, Clay_GetOpenElementId());
}

// The keys can choose this control. True if they have.
static bool slot(uint32_t id, bool sides) {
    if (W.dialogBefore && W.inDialog == 0) return false;   // behind a dialog
    int mine = W.slots++;
    if (mine < MAX_SLOTS) { W.slot[mine].id = id; W.slot[mine].sides = sides; }
    const bool chosen = W.keysInUse && mine == W.focus;
    if (chosen && W.said != id) { W.said = id; W.sayNext = true; }
    const Block* b = top_block();
    if (chosen && W.reveal) {
        if (b && b->scroll) opx_ui_scroll_to((Clay_ElementId){.id = b->scroll}, (Clay_ElementId){.id = id});
        W.reveal = false;
    }
    return chosen;
}

typedef OPXPress Press;

static Press press_as(Clay_ElementId id, bool sides) {
    if (W.disabled) {   // seen, but not used
        W.lastId = id.id;
        W.lastHovered = Clay_PointerOver(id);
        if (W.lastHovered) W.overControl = true;
        return (Press){0};
    }
    Press p = {.focused = slot(id.id, sides)};
    p.hovered = Clay_PointerOver(id);
    if (p.hovered && W.in.mouseClicked) W.pressed = id.id;
    p.clicked = (p.hovered && W.in.mouseReleased && W.pressed == id.id) || (p.focused && W.accept);
    p.held = W.pressed == id.id && W.in.mouseDown && p.hovered;
    W.lastId = id.id;
    W.lastHovered = p.hovered;
    if (p.hovered) W.overControl = true;
    return p;
}

static Press press(Clay_ElementId id) { return press_as(id, false); }

OPXPress opx_widgets_press(Clay_ElementId id) { return press(id); }
const OPXUIInput* opx_widgets_in(void) { return &W.in; }
int16_t opx_widgets_z(void) { return current_z(); }

// In a column the controls are as wide as the widest of them, so their edges line up; in a row,
// or outside any block, each keeps its own width
static Clay_SizingAxis take_width(float fallback) {
    float w = W.nextWidth;
    W.nextWidth = 0;
    if (w == OPX_UI_FILL) return CLAY_SIZING_GROW(0);
    if (w > 0) return CLAY_SIZING_FIXED(w);
    const Block* b = top_block();
    if (b && !b->row) return CLAY_SIZING_GROW(fallback > 0 ? fallback : 0, 0);
    return fallback > 0 ? CLAY_SIZING_FIXED(fallback) : CLAY_SIZING_FIT(0);
}

static Clay_BorderElementConfig focus_ring(bool focused, Clay_BorderElementConfig otherwise) {
    return focused ? outline(theme.focus, 2) : otherwise;
}

void opx_ui_width(float width) { W.nextWidth = width; }

void opx_ui_keys(bool on) {
    if (on && !W.keysEverywhere) W.focus = 0;   // a new screen starts at its first control
    W.keysEverywhere = on;
}

bool opx_ui_hovered(void) { return W.lastHovered; }

bool opx_ui_wants_mouse(void) {
    return W.pressed || W.dragging || W.dialogNow || W.dialogBefore || opx_widgets_over();
}

bool opx_widgets_over(void) {
    if (W.overControl) return true;
    for (int i = 0; i < W.panelCountBefore; i++)
        if (Clay_PointerOver((Clay_ElementId){.id = W.panelsBefore[i]})) return true;
    return false;
}

// ── Buttons ───────────────────────────────────────────────────────────────────

bool opx_ui_button(const char* label) { return opx_ui_button_styled(label, OPX_UI_NORMAL); }

bool opx_ui_button_styled(const char* label, OPXUIStyle style) {
    Clay_String full = store(label, (int)strlen(label));
    Clay_ElementId id = id_of(full, 0);
    Press p = press(id);

    Clay_Color bg = theme.control, hover = theme.controlHover, down = theme.controlPressed, ink = theme.text;
    Clay_BorderElementConfig edge = {0};
    switch (style) {
    case OPX_UI_PRIMARY:
        bg = theme.accent; hover = theme.accentHover; down = opx_ui_mix(theme.accent, OPX_UI_HEX(0x000000), 0.18f);
        ink = theme.textOnAccent;
        break;
    case OPX_UI_DANGER:
        bg = theme.danger; hover = opx_ui_mix(theme.danger, OPX_UI_HEX(0xFFFFFF), 0.14f);
        down = opx_ui_mix(theme.danger, OPX_UI_HEX(0x000000), 0.2f); ink = OPX_UI_HEX(0xFFFFFF);
        break;
    case OPX_UI_GHOST:
        bg = opx_ui_fade(theme.control, 0); hover = opx_ui_fade(theme.control, 0.7f); down = theme.control; ink = theme.accent;
        edge = outline(theme.panelBorder, theme.borderWidth);
        break;
    default:
        edge = outline(opx_ui_mix(theme.control, theme.panelBorder, 0.6f), theme.borderWidth);
        break;
    }
    if (W.disabled) {
        bg = hover = down = opx_ui_fade(theme.control, 0.45f);
        ink = opx_ui_fade(theme.textMuted, 0.8f);
        edge = outline(opx_ui_fade(theme.panelBorder, 0.6f), theme.borderWidth);
    }

    open_with(id, (Clay_ElementDeclaration){
        .layout = {.sizing = {take_width(0), CLAY_SIZING_FIXED(BIG(theme.controlHeight))},
                   .padding = {(uint16_t)(theme.padding + 2), (uint16_t)(theme.padding + 2), 0, 0},
                   .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = p.held ? down : p.hovered || p.focused ? hover : bg,
        .cornerRadius = corners(theme.radius),
        .border = focus_ring(p.focused, edge),
    });
    text_element(shown(full), theme.textSize, ink, theme.font);
    Clay__CloseElement();
    return p.clicked;
}

bool opx_ui_icon_button(const char* idText, OPXUIPicture picture, float size) {
    Clay_String full = store(idText, (int)strlen(idText));
    Clay_ElementId id = id_of(full, 0);
    Press p = press(id);
    float box = size + 12.0f;
    open_with(id, (Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_FIXED(box), CLAY_SIZING_FIXED(box)}, .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = p.held ? theme.controlPressed : p.hovered || p.focused ? theme.controlHover : theme.control,
        .cornerRadius = corners(theme.radius),
        .border = focus_ring(p.focused, (Clay_BorderElementConfig){0}),
    });
    opx_ui_image(picture, size, size);
    Clay__CloseElement();
    return p.clicked;
}

// ── Ticks and switches ────────────────────────────────────────────────────────

// A row that is clicked as a whole: the mark, then the words
static Press open_row_as(Clay_String full, bool sides) {
    Clay_ElementId id = id_of(full, 0);
    Press p = press_as(id, sides);
    open_with(id, (Clay_ElementDeclaration){
        .layout = {.sizing = {take_width(0), CLAY_SIZING_FIXED(BIG(theme.controlHeight))}, .childGap = theme.gap,
                   .padding = {4, 8, 0, 0}, .childAlignment = {.y = CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = p.hovered || p.focused ? opx_ui_fade(theme.control, 0.5f) : opx_ui_fade(theme.control, 0),
        .cornerRadius = corners(theme.radius),
        .border = focus_ring(p.focused, (Clay_BorderElementConfig){0}),
    });
    return p;
}

static Press open_row(Clay_String full) { return open_row_as(full, false); }

static void close_row(Clay_String full) {
    text_element(shown(full), theme.textSize, theme.text, theme.font);
    Clay__CloseElement();
}

bool opx_ui_checkbox(const char* label, bool* value) {
    Clay_String full = store(label, (int)strlen(label));
    Press p = open_row(full);
    if (p.clicked) *value = !*value;
    float s = 22;
    open_auto((Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_FIXED(s), CLAY_SIZING_FIXED(s)}, .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = *value ? theme.accent : theme.control,
        .cornerRadius = corners(theme.radius * 0.6f),
        .border = outline(*value ? theme.accent : theme.panelBorder, theme.borderWidth + 0.5f),
    });
    if (*value) {   // the tick: a small block of the background colour
        open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_FIXED(10), CLAY_SIZING_FIXED(10)}},
                                            .backgroundColor = theme.textOnAccent, .cornerRadius = corners(2)});
        Clay__CloseElement();
    }
    Clay__CloseElement();
    close_row(full);
    return p.clicked;
}

bool opx_ui_toggle(const char* label, bool* value) {
    Clay_String full = store(label, (int)strlen(label));
    Press p = open_row_as(full, true);
    if (p.clicked || (p.focused && (W.left || W.right))) {
        bool was = *value;
        *value = p.clicked ? !*value : W.right;
        p.clicked = was != *value;
    }
    open_auto((Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_FIXED(42), CLAY_SIZING_FIXED(24)}, .padding = CLAY_PADDING_ALL(3),
                   .childAlignment = {*value ? CLAY_ALIGN_X_RIGHT : CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = *value ? theme.accent : theme.control,
        .cornerRadius = corners(12),
        .border = outline(*value ? theme.accent : theme.panelBorder, theme.borderWidth),
    });
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_FIXED(18), CLAY_SIZING_FIXED(18)}},
                                        .backgroundColor = *value ? theme.textOnAccent : theme.textMuted,
                                        .cornerRadius = corners(9)});
    Clay__CloseElement();
    Clay__CloseElement();
    close_row(full);
    return p.clicked;
}

bool opx_ui_radio(const char* label, int* value, int option) {
    Clay_String full = store(label, (int)strlen(label));
    Press p = open_row(full);
    bool changed = p.clicked && *value != option;
    if (p.clicked) *value = option;
    bool on = *value == option;
    open_auto((Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_FIXED(22), CLAY_SIZING_FIXED(22)}, .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = theme.control,
        .cornerRadius = corners(11),
        .border = outline(on ? theme.accent : theme.panelBorder, on ? 2.0f : theme.borderWidth + 0.5f),
    });
    if (on) {
        open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_FIXED(10), CLAY_SIZING_FIXED(10)}},
                                            .backgroundColor = theme.accent, .cornerRadius = corners(5)});
        Clay__CloseElement();
    }
    Clay__CloseElement();
    close_row(full);
    return changed;
}

// ── Sliders and choices ───────────────────────────────────────────────────────

// The label on the left and what it is set to on the right, over the control
static void caption(Clay_String label, Clay_String value) {
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0)}, .childGap = theme.gap}});
    text_element(shown(label), theme.textSize, theme.text, theme.font);
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0)}}});
    Clay__CloseElement();
    text_element(value, theme.textSize, theme.textMuted, theme.font);
    Clay__CloseElement();
}

typedef enum { SHOW_PERCENT, SHOW_TENTHS, SHOW_WHOLE } Shown;

// A slider of any numbers; `step` is how far one key press moves it
static bool slide(Clay_String full, float* value, float min, float max, float step, Shown how) {
    Clay_ElementId id = id_of(full, 0);
    Press p = press_as(id, true);
    float before = *value;
    float range = max - min;

    if (p.hovered && W.in.mouseClicked) W.dragging = id.id;
    if (W.dragging == id.id) {
        Clay_ElementData track = Clay_GetElementData(id);
        if (track.found && track.boundingBox.width > 0 && range != 0)
            *value = min + opx_clamp01((W.in.mouseX - track.boundingBox.x) / track.boundingBox.width) * range;
    }
    if (p.focused && W.left)  *value -= step;
    if (p.focused && W.right) *value += step;
    *value = range >= 0 ? opx_clamp(*value, min, max) : opx_clamp(*value, max, min);
    float fraction = range != 0 ? opx_clamp01((*value - min) / range) : 0;
    Clay_String shownValue = how == SHOW_PERCENT ? opx_ui_string("%d%%", (int)lroundf((min == 0 || max <= 1 ? fraction : *value) * 100))   // 1 to 2 is 100% to 200%
                           : how == SHOW_TENTHS  ? opx_ui_string("%.1f", (double)*value)
                                                 : opx_ui_string("%.0f", (double)roundf(*value));

    Clay_SizingAxis width = take_width(BIG(1) * theme.controlWidth);
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {width, CLAY_SIZING_FIT(0)}, .padding = {4, 4, 0, 0},
                                                   .layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = 4}});
    caption(full, shownValue);
    bool active = p.hovered || p.focused || W.dragging == id.id;
    open_with(id, (Clay_ElementDeclaration){   // a tall strip to aim at, with the thin track in it
        .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(20)}, .childAlignment = {.y = CLAY_ALIGN_Y_CENTER}},
        .cornerRadius = corners(10),
        .border = focus_ring(p.focused, (Clay_BorderElementConfig){0}),
    });
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(6)}},
                                        .backgroundColor = theme.control, .cornerRadius = corners(3)});
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_PERCENT(fraction), CLAY_SIZING_GROW(0)}},
                                        .backgroundColor = active ? theme.accentHover : theme.accent, .cornerRadius = corners(3)});
    Clay__CloseElement();
    Clay__CloseElement();
    // The knob sits on the track where the value is; how wide the track is comes from the last frame
    Clay_ElementData track = Clay_GetElementData(id);
    float knob = active ? 18.0f : 16.0f;
    open_auto((Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_FIXED(knob), CLAY_SIZING_FIXED(knob)}},
        .backgroundColor = theme.text,
        .cornerRadius = corners(knob * 0.5f),
        .border = outline(theme.accent, 2),
        .floating = {.offset = {fraction * (track.found ? track.boundingBox.width : 0.0f), 0},
                     .zIndex = (int16_t)(current_z() + 1),
                     .attachPoints = {CLAY_ATTACH_POINT_CENTER_CENTER, CLAY_ATTACH_POINT_LEFT_CENTER},
                     .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH, .attachTo = CLAY_ATTACH_TO_PARENT},
    });
    Clay__CloseElement();
    Clay__CloseElement();
    Clay__CloseElement();
    return *value != before;
}

bool opx_ui_slider(const char* label, float* value, float min, float max) {
    Clay_String full = store(label, (int)strlen(label));
    float range = fabsf(max - min);
    return slide(full, value, min, max, (max - min) / 20.0f, range <= 1.0f ? SHOW_PERCENT : range <= 20.0f ? SHOW_TENTHS : SHOW_WHOLE);
}

bool opx_ui_slider_int(const char* label, int* value, int min, int max) {
    Clay_String full = store(label, (int)strlen(label));
    float f = (float)*value;
    slide(full, &f, (float)min, (float)max, 1.0f, SHOW_WHOLE);
    int now = (int)lroundf(f);
    bool changed = now != *value;
    *value = now;
    return changed;
}

bool opx_ui_choice(const char* label, int* index, const char* const* options, int count) {
    if (count <= 0) return false;
    Clay_String full = store(label, (int)strlen(label));
    Clay_ElementId id = id_of(full, 0), back = id_of(full, 1), next = id_of(full, 2);
    bool focused = slot(id.id, true);
    bool overBack = Clay_PointerOver(back), overNext = Clay_PointerOver(next);
    int before = *index;
    if (W.in.mouseClicked && overBack) *index -= 1;
    if (W.in.mouseClicked && overNext) *index += 1;
    if (focused && W.left) *index -= 1;
    if (focused && (W.right || W.accept)) *index += 1;
    *index = opx_mod(*index, count);
    W.lastId = id.id;
    W.lastHovered = Clay_PointerOver(id);
    if (W.lastHovered) W.overControl = true;

    open_with(id, (Clay_ElementDeclaration){
        .layout = {.sizing = {take_width(0), CLAY_SIZING_FIXED(BIG(theme.controlHeight))}, .childGap = theme.gap,
                   .padding = {4, 4, 0, 0}, .childAlignment = {.y = CLAY_ALIGN_Y_CENTER}},
        .cornerRadius = corners(theme.radius),
        .border = focus_ring(focused, (Clay_BorderElementConfig){0}),
    });
    text_element(shown(full), theme.textSize, theme.text, theme.font);
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0)}}});
    Clay__CloseElement();
    const Clay_ElementId arrows[2] = {back, next};
    for (int k = 0; k < 2; k++) {
        bool over = k == 0 ? overBack : overNext;
        if (k == 1) {
            open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_FIT(96, 0), CLAY_SIZING_FIT(0)},
                                                           .childAlignment = {.x = CLAY_ALIGN_X_CENTER}}});
            const char* o = options[*index] ? options[*index] : "";
            text_element(store(o, (int)strlen(o)), theme.textSize, theme.accent, theme.font);
            Clay__CloseElement();
        }
        open_with(arrows[k], (Clay_ElementDeclaration){
            .layout = {.sizing = {CLAY_SIZING_FIXED(28), CLAY_SIZING_FIXED(28)}, .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
            .backgroundColor = over ? theme.controlHover : theme.control,
            .cornerRadius = corners(theme.radius * 0.75f),
        });
        text_element(k == 0 ? CLAY_STRING("<") : CLAY_STRING(">"), theme.textSize, theme.text, theme.font);
        Clay__CloseElement();
    }
    Clay__CloseElement();
    return *index != before;
}

// ── Typing ────────────────────────────────────────────────────────────────────

bool opx_ui_text_field(const char* idText, OPXTextField* field) {
    Clay_String full = store(idText, (int)strlen(idText));
    Clay_ElementId id = id_of(full, 0);
    Press p = press(id);
    bool typingHere = W.typing == id.id && W.keyboard && W.keyboard->textField == field;
    bool submitted = false;

    if (W.typing == id.id && !typingHere) {   // it ended: Enter, Escape, or someone else
        submitted = field->state == OPX_TEXT_SUBMITTED;
        W.typing = 0;
    }
    if (p.clicked && !typingHere && W.keyboard) {
        opx_input_text_begin(W.keyboard, field);
        W.typing = id.id;
        typingHere = true;
    } else if (typingHere && W.in.mouseClicked && !p.hovered) {   // clicked somewhere else
        opx_input_text_end(W.keyboard);
        W.typing = 0;
        typingHere = false;
    }

    open_with(id, (Clay_ElementDeclaration){
        .layout = {.sizing = {take_width(BIG(1) * theme.controlWidth), CLAY_SIZING_FIXED(BIG(theme.controlHeight))},
                   .padding = {12, 12, 0, 0}, .childAlignment = {.y = CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = typingHere ? opx_ui_mix(theme.control, theme.panel, 0.5f) : theme.control,
        .cornerRadius = corners(theme.radius),
        .border = focus_ring(p.focused, outline(typingHere ? theme.accent : theme.panelBorder, typingHere ? 2.0f : theme.borderWidth)),
        .clip = {.horizontal = true},
    });
    bool blink = fmodf(W.time, 1.0f) < 0.55f;
    Clay_String text = opx_ui_string("%s%s", field->text, typingHere && blink ? "|" : "");
    text_element(text, theme.textSize, theme.text, theme.font);
    Clay__CloseElement();
    return submitted;
}

// ── Showing things ────────────────────────────────────────────────────────────

static void bar(float fraction, Clay_Color color, float height, Clay_String words) {
    open_auto((Clay_ElementDeclaration){
        .layout = {.sizing = {take_width(BIG(1) * theme.controlWidth), CLAY_SIZING_FIXED(height)}},
        .backgroundColor = theme.control,
        .cornerRadius = corners(height * 0.5f),
        .border = outline(theme.panelBorder, theme.borderWidth),
    });
    if (fraction > 0.0f) {
        open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_PERCENT(opx_clamp01(fraction)), CLAY_SIZING_GROW(0)}},
                                            .backgroundColor = color, .cornerRadius = corners(height * 0.5f)});
        Clay__CloseElement();
    }
    if (words.length > 0) {
        open_auto((Clay_ElementDeclaration){
            .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)}, .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
            .floating = {.zIndex = (int16_t)(current_z() + 1),
                         .attachPoints = {CLAY_ATTACH_POINT_CENTER_CENTER, CLAY_ATTACH_POINT_CENTER_CENTER},
                         .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH, .attachTo = CLAY_ATTACH_TO_PARENT},
        });
        text_element(words, theme.smallSize, theme.text, theme.font);
        Clay__CloseElement();
    }
    Clay__CloseElement();
}

void opx_ui_progress(float fraction) { bar(fraction, theme.accent, 10, (Clay_String){0}); }

void opx_ui_meter(const char* label, float value, float max, Clay_Color color) {
    Clay_String words = label && *label ? opx_ui_string("%s  %.0f / %.0f", label, (double)value, (double)max)
                                        : opx_ui_string("%.0f / %.0f", (double)value, (double)max);
    bar(max > 0 ? value / max : 0, color, 22, words);
}

void opx_ui_image(OPXUIPicture picture, float width, float height) {
    void* image = W.ui ? opx_ui_picture(W.ui, picture) : NULL;
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_FIXED(width), CLAY_SIZING_FIXED(height)}},
                                        .image = {image}});
    Clay__CloseElement();
}

void opx_ui_art_image(const OPXArtPlayer* player, float scale) {
    OPXUIPicture picture = opx_ui_art(player);
    float w = picture.src.w > 0 ? picture.src.w : 16, h = picture.src.h > 0 ? picture.src.h : 16;
    opx_ui_image(picture, w * scale, h * scale);
}

void opx_ui_separator(void) {
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(1)}},
                                        .backgroundColor = theme.panelBorder});
    Clay__CloseElement();
}

void opx_ui_space(float pixels) {
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_FIXED(pixels), CLAY_SIZING_FIXED(pixels)}}});
    Clay__CloseElement();
}

void opx_ui_grow(void) {
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)}}});
    Clay__CloseElement();
}

static void note(Clay_String text, Clay_FloatingElementConfig where, float alpha) {
    open_auto((Clay_ElementDeclaration){
        .layout = {.padding = {12, 12, 8, 8}},
        .backgroundColor = opx_ui_fade(opx_ui_mix(theme.panel, theme.control, 0.4f), alpha * (theme.panel.a / 255.0f)),
        .cornerRadius = corners(theme.radius),
        .border = outline(opx_ui_fade(theme.panelBorder, alpha), theme.borderWidth),
        .floating = where,
    });
    text_element(text, theme.smallSize, opx_ui_fade(theme.text, alpha), theme.font);
    Clay__CloseElement();
}

void opx_ui_tooltip(const char* format, ...) {
    if (!W.lastHovered) return;
    FORMATTED(s);
    float x = W.in.mouseX + 14, y = W.in.mouseY + 18;
    if (x > W.width - 200) x = W.in.mouseX - 200;   // keep it on the screen
    if (y > W.height - 40) y = W.in.mouseY - 40;
    note(s, (Clay_FloatingElementConfig){.offset = {x, y}, .zIndex = 300, .attachTo = CLAY_ATTACH_TO_ROOT,
                                         .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH}, 1);
}

void opx_ui_toast(const char* format, ...) {
    if (W.toastCount == MAX_TOASTS) {   // the oldest makes room
        memmove(&W.toasts[0], &W.toasts[1], sizeof(W.toasts[0]) * (MAX_TOASTS - 1));
        W.toastCount--;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(W.toasts[W.toastCount].text, sizeof(W.toasts[0].text), format ? format : "", args);
    va_end(args);
    W.toasts[W.toastCount++].left = TOAST_TIME;
}

// ── Turning controls off ──────────────────────────────────────────────────────

void opx_ui_enabled(bool on) { W.disabled = !on; }

// ── Lists and tabs ────────────────────────────────────────────────────────────

bool opx_ui_list_item(const char* label, bool selected) {
    Clay_String full = store(label, (int)strlen(label));
    Clay_ElementId id = id_of(full, 1);
    Press p = press(id);
    Clay_Color bg = selected ? opx_ui_fade(theme.accent, 0.22f)
                  : p.held ? theme.controlPressed : p.hovered || p.focused ? opx_ui_fade(theme.controlHover, 0.8f)
                  : opx_ui_fade(theme.control, 0);
    open_with(id, (Clay_ElementDeclaration){
        .layout = {.sizing = {take_width(BIG(1) * theme.controlWidth), CLAY_SIZING_FIXED(BIG(theme.controlHeight))},
                   .padding = {theme.padding, theme.padding, 0, 0},
                   .childAlignment = {CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = bg,
        .cornerRadius = corners(theme.radius * 0.75f),
        .border = focus_ring(p.focused, selected ? (Clay_BorderElementConfig){.color = theme.accent, .width = {3, 0, 0, 0, 0}}
                                                 : (Clay_BorderElementConfig){0}),
    });
    Clay_Color ink = W.disabled ? theme.textMuted : selected ? theme.accent : theme.text;
    text_element(shown(full), theme.textSize, ink, theme.font);
    Clay__CloseElement();
    return p.clicked;
}

bool opx_ui_list(int* selected, const char* const* items, int count) {
    bool changed = false;
    char label[256];
    for (int i = 0; i < count; i++) {
        snprintf(label, sizeof(label), "%s##list%d", items[i] ? items[i] : "", i);
        if (opx_ui_list_item(label, *selected == i) && *selected != i) {
            *selected = i;
            changed = true;
        }
    }
    return changed;
}

bool opx_ui_tabs(int* index, const char* const* names, int count) {
    int before = *index;
    // The strip is one stop for the keys: left and right open the tab beside
    const Clay_ElementId strip = id_of(store(count > 0 && names[0] ? names[0] : "", count > 0 && names[0] ? (int)strlen(names[0]) : 0), 90);
    bool focused = !W.disabled && slot(strip.id, true);
    if (focused && W.left && *index > 0) *index -= 1;
    if (focused && W.right && *index + 1 < count) *index += 1;
    open_with(strip, (Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0)}, .childGap = 4},
        .border = focus_ring(focused, (Clay_BorderElementConfig){.color = theme.panelBorder, .width = {0, 0, 0, 1, 0}}),
        .cornerRadius = corners(focused ? theme.radius : 0),
    });
    char label[256];
    for (int i = 0; i < count; i++) {
        snprintf(label, sizeof(label), "%s##tab%d", names[i] ? names[i] : "", i);
        Clay_String full = store(label, (int)strlen(label));
        Clay_ElementId id = id_of(full, 2);
        bool hovered = !W.disabled && Clay_PointerOver(id);
        if (hovered) {
            W.overControl = true;
            if (W.in.mouseClicked) W.pressed = id.id;
            if (W.in.mouseReleased && W.pressed == id.id) *index = i;
        }
        bool open = *index == i;
        open_with(id, (Clay_ElementDeclaration){
            .layout = {.sizing = {CLAY_SIZING_FIT(0), CLAY_SIZING_FIXED(BIG(theme.controlHeight))},
                       .padding = {theme.padding, theme.padding, 0, 0},
                       .childAlignment = {CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER}},
            .backgroundColor = hovered ? opx_ui_fade(theme.controlHover, 0.6f) : opx_ui_fade(theme.control, 0),
            .cornerRadius = {theme.radius, theme.radius, 0, 0},
            .border = open ? (Clay_BorderElementConfig){.color = theme.accent, .width = {0, 0, 0, 3, 0}} : (Clay_BorderElementConfig){0},
        });
        text_element(shown(full), theme.textSize, open ? theme.accent : W.disabled ? opx_ui_fade(theme.textMuted, 0.7f) : theme.textMuted, theme.font);
        Clay__CloseElement();
    }
    Clay__CloseElement();
    return *index != before;
}

// ── Tables ────────────────────────────────────────────────────────────────────

static Clay_SizingAxis column_width(int column) {
    float w = column < MAX_COLUMNS ? W.table.widths[column] : 0;
    return w > 0 ? CLAY_SIZING_FIXED(w) : CLAY_SIZING_GROW(0);
}

void opx_ui_table_begin(const char* const* headers, const float* widths, int columns) {
    if (columns > MAX_COLUMNS) columns = MAX_COLUMNS;
    W.table.columns = columns;
    W.table.row = 0;
    W.table.rowOpen = false;
    for (int i = 0; i < columns; i++) W.table.widths[i] = widths ? widths[i] : 0;
    Clay_ElementDeclaration d = column_of(2);
    d.layout.sizing.width = take_width(BIG(1) * theme.controlWidth * 2);
    open_auto(d);
    push_block(1, false, false, current_z());
    if (!headers) return;
    open_auto((Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(BIG(theme.controlHeight * 0.9f))},
                   .padding = {theme.padding / 2, theme.padding / 2, 0, 0}, .childGap = theme.gap,
                   .childAlignment = {.y = CLAY_ALIGN_Y_CENTER}},
        .border = {.color = theme.panelBorder, .width = {0, 0, 0, 1, 0}},
    });
    for (int i = 0; i < columns; i++) {
        open_auto((Clay_ElementDeclaration){.layout = {.sizing = {column_width(i), CLAY_SIZING_FIT(0)}}});
        text_element(store(headers[i] ? headers[i] : "", (int)strlen(headers[i] ? headers[i] : "")),
                     theme.smallSize, theme.textMuted, theme.font);
        Clay__CloseElement();
    }
    Clay__CloseElement();
}

static void close_table_row(void) {
    if (!W.table.rowOpen) return;
    for (; W.table.cell < W.table.columns; W.table.cell++) {   // cells left out stay empty
        open_auto((Clay_ElementDeclaration){.layout = {.sizing = {column_width(W.table.cell), CLAY_SIZING_FIT(0)}}});
        Clay__CloseElement();
    }
    Clay__CloseElement();
    W.table.rowOpen = false;
}

bool opx_ui_table_row(bool selected) {
    close_table_row();
    Clay_ElementId id = Clay__HashStringWithOffset(CLAY_STRING("opx_table_row"), (uint32_t)W.table.row, Clay_GetOpenElementId());
    Press p = press(id);
    Clay_Color stripe = W.table.row % 2 ? opx_ui_fade(theme.control, 0.35f) : opx_ui_fade(theme.control, 0);
    open_with(id, (Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(BIG(theme.controlHeight))},
                   .padding = {theme.padding / 2, theme.padding / 2, 0, 0}, .childGap = theme.gap,
                   .childAlignment = {.y = CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = selected ? opx_ui_fade(theme.accent, 0.22f) : p.hovered || p.focused ? opx_ui_fade(theme.controlHover, 0.8f) : stripe,
        .cornerRadius = corners(theme.radius * 0.5f),
        .border = focus_ring(p.focused, (Clay_BorderElementConfig){0}),
    });
    W.table.rowOpen = true;
    W.table.cell = 0;
    W.table.row++;
    return p.clicked;
}

void opx_ui_table_cell(const char* format, ...) {
    if (!W.table.rowOpen || W.table.cell >= W.table.columns) return;
    FORMATTED(s);
    open_auto((Clay_ElementDeclaration){.layout = {.sizing = {column_width(W.table.cell), CLAY_SIZING_FIT(0)}}});
    text_element(s, theme.textSize, W.disabled ? theme.textMuted : theme.text, theme.font);
    Clay__CloseElement();
    W.table.cell++;
}

void opx_ui_table_end(void) {
    close_table_row();
    W.table.columns = 0;
    opx_ui_end();
}

// ── Menu screens ──────────────────────────────────────────────────────────────

void opx_menu_open(OPXMenu* menu, int screen) {
    if (menu->depth < OPX_MENU_DEPTH) menu->stack[menu->depth++] = screen;
    W.focus = 0;
}

void opx_menu_replace(OPXMenu* menu, int screen) {
    if (menu->depth == 0) opx_menu_open(menu, screen);
    else menu->stack[menu->depth - 1] = screen;
    W.focus = 0;
}

void opx_menu_back(OPXMenu* menu) {
    if (menu->depth > 0) menu->depth--;
    W.focus = 0;
}

void opx_menu_close(OPXMenu* menu) {
    menu->depth = 0;
    W.focus = 0;
}

int opx_menu_screen(const OPXMenu* menu) { return menu->depth > 0 ? menu->stack[menu->depth - 1] : -1; }

bool opx_menu_is_open(const OPXMenu* menu) { return menu->depth > 0; }

bool opx_ui_menu_begin(OPXMenu* menu, int screen, const char* title) {
    if (opx_menu_screen(menu) != screen) return false;
    if (W.in.navBack && !W.backTaken) {   // Escape: one screen back
        W.backTaken = true;
        opx_menu_back(menu);
        return false;
    }
    opx_ui_dialog_begin(NULL);
    opx_ui_row_begin();
    bool back = opx_ui_button_styled(menu->depth > 1 ? "< Back##menu" : "Close##menu", OPX_UI_GHOST);
    if (title && *title) text_element(store(title, (int)strlen(title)), theme.titleSize, theme.text, theme.titleFont);
    opx_ui_end();
    opx_ui_separator();
    if (back && !W.backTaken) {
        W.backTaken = true;
        opx_menu_back(menu);
    }
    return true;
}

// ── Stories ───────────────────────────────────────────────────────────────────

bool opx_ui_story(OPXStory* story) {
    if (!story) return false;
    float width = fminf(W.width - 4.0f * theme.margin, 640.0f);
    Clay_ElementDeclaration d = column_of((uint16_t)(theme.gap + 2));
    d.layout.sizing.width = CLAY_SIZING_FIXED(width);
    open_auto(d);
    for (int i = 0; i < opx_story_line_count(story); i++) {
        OPXStoryLine line = opx_story_line(story, i);
        if (line.speaker) {
            Clay_ElementDeclaration said = column_of(2);
            said.layout.sizing.width = CLAY_SIZING_GROW(0);
            open_auto(said);
            text_element(store(line.speaker, (int)strlen(line.speaker)), theme.smallSize, theme.accent, theme.font);
            opx_ui_width(width);
            opx_ui_rich("%s", line.text);
            Clay__CloseElement();
        } else {
            opx_ui_width(width);
            opx_ui_rich("%s", line.text);
        }
    }
    bool chose = false;
    int count = opx_story_choice_count(story);
    if (count > 0) opx_ui_space(4);
    push_block(0, false, false, current_z());   // the buttons share the column's width
    bool wasDisabled = W.disabled;
    for (int i = 0; i < count && !chose; i++) {
        OPXStoryChoice c = opx_story_choice(story, i);
        char label[512];
        if (c.chance >= 0) snprintf(label, sizeof(label), "%s   (%d%%)##story%d", c.text, (int)(c.chance * 100.0f + 0.5f), i);
        else if (!c.enabled && c.needs) snprintf(label, sizeof(label), "%s   [needs %s]##story%d", c.text, c.needs, i);
        else snprintf(label, sizeof(label), "%s##story%d", c.text, i);
        W.disabled = wasDisabled || !c.enabled;
        W.nextWidth = OPX_UI_FILL;
        if (opx_ui_button(label)) chose = opx_story_choose(story, i);
    }
    W.disabled = wasDisabled;
    opx_ui_end();
    if (count == 0 && opx_story_ended(story)) text_element(CLAY_STRING("The end"), theme.smallSize, theme.textMuted, theme.font);
    Clay__CloseElement();
    return chose;
}

void opx_ui_cover(Clay_Color color) {
    if (color.a <= 0.0f) return;
    open_auto((Clay_ElementDeclaration){
        .layout = {.sizing = {CLAY_SIZING_FIXED(W.width), CLAY_SIZING_FIXED(W.height)}},
        .backgroundColor = color,
        .floating = {.zIndex = 1000, .attachTo = CLAY_ATTACH_TO_ROOT,
                     .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_CAPTURE},
    });
    Clay__CloseElement();
    if (color.a > 128.0f) W.overControl = true;   // mostly covered: clicks are not the game's
}

void opx_widgets_end(float dt) {
    while (W.depth > 0) opx_ui_end();   // a block that was left early
    if (W.toastCount == 0) return;
    open_auto((Clay_ElementDeclaration){
        .layout = {.layoutDirection = CLAY_TOP_TO_BOTTOM, .childGap = 8, .childAlignment = {.x = CLAY_ALIGN_X_CENTER}},
        .floating = {.offset = {0, -theme.margin * 2.0f}, .zIndex = 250, .attachTo = CLAY_ATTACH_TO_ROOT,
                     .attachPoints = {CLAY_ATTACH_POINT_CENTER_BOTTOM, CLAY_ATTACH_POINT_CENTER_BOTTOM},
                     .pointerCaptureMode = CLAY_POINTER_CAPTURE_MODE_PASSTHROUGH},
    });
    for (int i = 0; i < W.toastCount; i++) {
        float alpha = opx_clamp01(W.toasts[i].left / TOAST_FADE);
        Clay_String s = store(W.toasts[i].text, (int)strlen(W.toasts[i].text));
        open_auto((Clay_ElementDeclaration){
            .layout = {.padding = {16, 16, 10, 10}},
            .backgroundColor = opx_ui_fade(theme.panel, alpha * (theme.panel.a / 255.0f)),
            .cornerRadius = corners(theme.radius),
            .border = outline(opx_ui_fade(theme.accent, alpha), theme.borderWidth + 0.5f),
        });
        text_element(s, theme.textSize, opx_ui_fade(theme.text, alpha), theme.font);
        Clay__CloseElement();
    }
    Clay__CloseElement();

    int kept = 0;
    for (int i = 0; i < W.toastCount; i++) {
        W.toasts[i].left -= dt;
        if (W.toasts[i].left > 0) W.toasts[kept++] = W.toasts[i];
    }
    W.toastCount = kept;
}
