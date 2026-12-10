#include "opxium/ui.h"
#include <string.h>
#include <stdio.h>

// ── Internal helpers ──────────────────────────────────────────────────────────

static inline bool point_in_rect(float px, float py,
                                  float rx, float ry, float rw, float rh) {
    return px >= rx && px < rx + rw && py >= ry && py < ry + rh;
}

static void push_rect(OPXUIContext* ctx, float x, float y, float w, float h, OPXColor color) {
    if (ctx->drawCmdCount >= OPX_MAX_DRAW_CMDS) return;
    OPXDrawCmd* cmd = &ctx->drawCmds[ctx->drawCmdCount++];
    cmd->type       = OPX_DRAW_RECT;
    cmd->rect.x = x; cmd->rect.y = y;
    cmd->rect.w = w; cmd->rect.h = h;
    cmd->rect.color = color;
}

static void push_text(OPXUIContext* ctx, float x, float y, const char* text, OPXColor color) {
    if (ctx->drawCmdCount >= OPX_MAX_DRAW_CMDS) return;
    OPXDrawCmd* cmd = &ctx->drawCmds[ctx->drawCmdCount++];
    cmd->type       = OPX_DRAW_TEXT;
    cmd->text.x = x; cmd->text.y = y;
    cmd->text.color = color;
    snprintf(cmd->text.text, sizeof(cmd->text.text), "%s", text);
}

static uint64_t widget_id(const char* label) {
    // FNV-1a hash
    uint64_t h = 14695981039346656037ULL;
    for (const char* p = label; *p; p++) {
        h ^= (uint8_t)*p;
        h *= 1099511628211ULL;
    }
    return h;
}

// ── Lifecycle ─────────────────────────────────────────────────────────────────

void opx_ui_init(OPXUIContext* ctx, int screenWidth, int screenHeight) {
    memset(ctx, 0, sizeof(OPXUIContext));
    ctx->screenWidth  = screenWidth;
    ctx->screenHeight = screenHeight;
    ctx->cursor.padX  = 8.0f;
    ctx->cursor.padY  = 6.0f;
}

void opx_ui_begin_frame(OPXUIContext* ctx, OPXUIInput* input) {
    ctx->drawCmdCount = 0;
    ctx->hotItem      = 0;
    if (input) ctx->input = *input;
    ctx->cursor.x = ctx->cursor.padX;
    ctx->cursor.y = ctx->cursor.padY;
    ctx->cursor.rowHeight = 0.0f;
}

void opx_ui_end_frame(OPXUIContext* ctx) {
    if (!ctx->input.mouseDown)
        ctx->activeItem = 0;
}

// ── Layout ────────────────────────────────────────────────────────────────────

void opx_ui_set_cursor(OPXUIContext* ctx, float x, float y) {
    ctx->cursor.x = x;
    ctx->cursor.y = y;
}

void opx_ui_same_line(OPXUIContext* ctx) {
    ctx->cursor.y -= ctx->cursor.rowHeight + ctx->cursor.padY;
    ctx->cursor.x += ctx->cursor.padX;
}

void opx_ui_spacing(OPXUIContext* ctx, float px) {
    ctx->cursor.y += px;
}

// ── Widgets ───────────────────────────────────────────────────────────────────

bool opx_ui_button(OPXUIContext* ctx, const char* label, float w, float h) {
    uint64_t id = widget_id(label);
    float x = ctx->cursor.x, y = ctx->cursor.y;

    bool hovered = point_in_rect(ctx->input.mouseX, ctx->input.mouseY, x, y, w, h);
    if (hovered) ctx->hotItem = id;
    if (ctx->hotItem == id && ctx->input.mouseDown) ctx->activeItem = id;

    OPXColor bg = (ctx->activeItem == id) ? OPX_COLOR(0.4f,0.4f,0.5f,1)
                : (ctx->hotItem    == id) ? OPX_COLOR(0.3f,0.3f,0.4f,1)
                                          : OPX_COLOR(0.2f,0.2f,0.25f,1);
    push_rect(ctx, x, y, w, h, bg);
    push_text(ctx, x + w*0.5f - 4.0f*strlen(label), y + h*0.5f - 7.0f, label, OPX_COLOR_WHITE);

    ctx->cursor.y += h + ctx->cursor.padY;
    ctx->cursor.rowHeight = h;

    return hovered && ctx->input.mouseClicked;
}

bool opx_ui_checkbox(OPXUIContext* ctx, const char* label, bool* value) {
    uint64_t id = widget_id(label);
    float x = ctx->cursor.x, y = ctx->cursor.y;
    float size = 18.0f;

    bool hovered = point_in_rect(ctx->input.mouseX, ctx->input.mouseY, x, y, size, size);
    if (hovered) ctx->hotItem = id;

    bool changed = false;
    if (hovered && ctx->input.mouseClicked) {
        *value = !*value;
        changed = true;
    }

    push_rect(ctx, x, y, size, size, OPX_COLOR(0.2f,0.2f,0.25f,1));
    if (*value) push_rect(ctx, x+3, y+3, size-6, size-6, OPX_COLOR(0.3f,0.7f,1.0f,1));

    char buf[160];
    snprintf(buf, sizeof(buf), "  %s", label);
    push_text(ctx, x + size + ctx->cursor.padX, y + 2.0f, buf, OPX_COLOR_WHITE);

    ctx->cursor.y += size + ctx->cursor.padY;
    ctx->cursor.rowHeight = size;
    return changed;
}

bool opx_ui_slider(OPXUIContext* ctx, const char* label, float* value,
                   float min, float max, float w) {
    uint64_t id = widget_id(label);
    float x = ctx->cursor.x, y = ctx->cursor.y;
    float h = 16.0f;

    bool hovered = point_in_rect(ctx->input.mouseX, ctx->input.mouseY, x, y, w, h);
    if (hovered) ctx->hotItem = id;
    if (ctx->hotItem == id && ctx->input.mouseDown) ctx->activeItem = id;

    bool changed = false;
    if (ctx->activeItem == id) {
        float t = OPX_CLAMP((ctx->input.mouseX - x) / w, 0.0f, 1.0f);
        float newVal = min + t * (max - min);
        changed = (newVal != *value);
        *value = newVal;
    }

    float t = OPX_CLAMP((*value - min) / (max - min), 0.0f, 1.0f);
    push_rect(ctx, x,         y, w,     h, OPX_COLOR(0.15f,0.15f,0.2f,1));
    push_rect(ctx, x,         y, w * t, h, OPX_COLOR(0.3f,0.6f,1.0f,0.8f));
    push_rect(ctx, x+w*t-3,  y-2, 6,   h+4, OPX_COLOR_WHITE);

    char buf[160];
    snprintf(buf, sizeof(buf), "%s: %.2f", label, *value);
    push_text(ctx, x, y - 14.0f, buf, OPX_COLOR_WHITE);

    ctx->cursor.y += h + ctx->cursor.padY + 14.0f;
    ctx->cursor.rowHeight = h + 14.0f;
    return changed;
}

void opx_ui_label(OPXUIContext* ctx, const char* text) {
    push_text(ctx, ctx->cursor.x, ctx->cursor.y, text, OPX_COLOR_WHITE);
    ctx->cursor.y += 18.0f + ctx->cursor.padY;
    ctx->cursor.rowHeight = 18.0f;
}

void opx_ui_label_color(OPXUIContext* ctx, const char* text, OPXColor color) {
    push_text(ctx, ctx->cursor.x, ctx->cursor.y, text, color);
    ctx->cursor.y += 18.0f + ctx->cursor.padY;
    ctx->cursor.rowHeight = 18.0f;
}

void opx_ui_panel_begin(OPXUIContext* ctx, const char* title,
                         float x, float y, float w, float h) {
    push_rect(ctx, x, y, w, h, OPX_COLOR(0.1f, 0.1f, 0.14f, 0.9f));
    push_rect(ctx, x, y, w, 22.0f, OPX_COLOR(0.18f, 0.18f, 0.24f, 1.0f));
    push_text(ctx, x + 6.0f, y + 4.0f, title, OPX_COLOR_WHITE);

    ctx->cursor.x = x + ctx->cursor.padX;
    ctx->cursor.y = y + 22.0f + ctx->cursor.padY;
}

void opx_ui_panel_end(OPXUIContext* ctx) {
    (void)ctx; // no-op for now; future: pop layout stack
}

// ── Draw command access ───────────────────────────────────────────────────────

const OPXDrawCmd* opx_ui_get_draw_cmds(OPXUIContext* ctx, uint32_t* outCount) {
    if (outCount) *outCount = ctx->drawCmdCount;
    return ctx->drawCmds;
}
