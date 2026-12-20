#include "ui/hud.h"
#include "scripts/features.h"
#include <clay.h>
#include <stdio.h>
#include <string.h>

// Page 7: what the UI can draw. A framed window, a list that scrolls, pictures, round corners,
// borders and letters of many languages.

static const OPXPixelArt FRAME = {   // stretched by its middle, so the corners keep their shape
    .rows = {"..gggggg..",
             ".gyyyyyyg.",
             "gyddddddyg",
             "gyddddddyg",
             "gyddddddyg",
             "gyddddddyg",
             "gyddddddyg",
             "gyddddddyg",
             ".gyyyyyyg.",
             "..gggggg.."},
    .colors = {{'g', 0x6B4A2B}, {'y', 0xE0AC46}, {'d', 0x1C2238}},
};
static const OPXPixelArt GEM = {
    .rows = {"..ww..", ".wccb.", "wccccb", ".ccbb.", "..bb..", "......",
             "......", "..ww..", ".wccb.", "wccccb", ".ccbb.", "..bb.."},
    .frameH = 6, .fps = 3,
    .colors = {{'w', 0xFFFFFF}, {'c', 0x64D2FF}, {'b', 0x2A6FD6}},
};

static const struct { const char* name; const char* hello; } LANGUAGES[] = {
    {"Français", "Où est passée la clé du château ?"},
    {"Español", "¡El dragón duerme! ¿Quién lo despertó?"},
    {"Deutsch", "Überall glühen kleine Öfen"},
    {"Polski", "Żółta łódź płynie w ciszę"},
    {"Türkçe", "Işığı gördün mü, şövalye?"},
    {"Tiếng Việt", "Ngọn lửa không bao giờ tắt"},
    {"Ελληνικά", "Το φως δεν σβήνει ποτέ"},
    {"Русский", "Огонь никогда не погаснет"},
    {"Українська", "Їжак знайшов ключ"},
    {"Yorùbá", "Ẹ káàbọ̀ sí ilé wa"},
    {"Urhobo", "Migwo"},
    {"English", "The fire never goes out"},
};
#define LANGUAGE_COUNT (int)(sizeof(LANGUAGES) / sizeof(LANGUAGES[0]))

static const Clay_Color TEXT = {236, 240, 250, 255}, MUTED = {168, 180, 208, 255}, GOLD = {224, 172, 70, 255};

static void label(const char* text, uint16_t size, Clay_Color color) {
    Clay_String s = {.length = (int32_t)strlen(text), .chars = text};
    CLAY_TEXT(s, CLAY_TEXT_CONFIG({.fontSize = size, .textColor = color}));
}

static void row(Interface* page, OpxiumEngine* engine, int i, const OPXUIInput* input) {
    bool chosen = page->chosen == i;
    OPXUIPicture gem = opx_ui_art(&page->gem);
    if (chosen) memcpy(gem.tint, (uint8_t[4]){255, 180, 60, 255}, 4);
    CLAY(CLAY_IDI("Language", (uint32_t)i), {
        .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_FIT(0)}, .padding = {12, 12, 8, 8}, .childGap = 12,
                   .childAlignment = {.y = CLAY_ALIGN_Y_CENTER}},
        .backgroundColor = Clay_Hovered() ? (Clay_Color){70, 86, 130, 255} : (Clay_Color){44, 54, 84, 255},
        .cornerRadius = CLAY_CORNER_RADIUS(10),
        .border = {.color = GOLD, .width = chosen ? (Clay_BorderWidth){2, 2, 2, 2, 0} : (Clay_BorderWidth){0}},
    }) {
        if (Clay_Hovered() && input->mouseClicked) page->chosen = i;
        CLAY(CLAY_IDI("Gem", (uint32_t)i), {
            .layout = {.sizing = {CLAY_SIZING_FIXED(24), CLAY_SIZING_FIXED(24)}},
            .image = {opx_ui_picture(&engine->clayUi, gem)},
        }) {}
        CLAY(CLAY_IDI("Words", (uint32_t)i), {.layout = {.childGap = 2, .layoutDirection = CLAY_TOP_TO_BOTTOM}}) {
            label(LANGUAGES[i].name, 14, MUTED);
            label(LANGUAGES[i].hello, 20, TEXT);
        }
    }
}

// How much of the list is in sight, and where
static void scroll_bar(void) {
    Clay_ScrollContainerData list = Clay_GetScrollContainerData(CLAY_ID("List"));
    float seen = list.scrollContainerDimensions.height, all = list.contentDimensions.height;
    if (!list.found || all <= seen) return;
    CLAY(CLAY_ID("Bar"), {
        .layout = {.sizing = {CLAY_SIZING_FIXED(6), CLAY_SIZING_FIXED(seen * seen / all)}},
        .floating = {.attachTo = CLAY_ATTACH_TO_PARENT, .offset = {-8, 70 - list.scrollPosition->y * seen / all},
                     .attachPoints = {.element = CLAY_ATTACH_POINT_RIGHT_TOP, .parent = CLAY_ATTACH_POINT_RIGHT_TOP}},
        .backgroundColor = {224, 172, 70, 200}, .cornerRadius = CLAY_CORNER_RADIUS(3),
    }) {}
}

void interface_init(Interface* page, OpxiumEngine* engine) {
    page->frame = opx_assets_pixels(engine, "ui frame", &FRAME);
    opx_art_play(&page->gem, opx_assets_pixels(engine, "ui gem", &GEM), NULL);
}

void interface_ui(Interface* page, OpxiumEngine* engine, const OPXUIInput* input) {
    static char title[64];
    snprintf(title, sizeof(title), "%d languages, one font", LANGUAGE_COUNT);
    CLAY(CLAY_ID("Window"), {
        .layout = {.sizing = {CLAY_SIZING_FIXED(460), CLAY_SIZING_FIXED(440)}, .padding = CLAY_PADDING_ALL(24), .childGap = 12,
                   .layoutDirection = CLAY_TOP_TO_BOTTOM},
        .image = {opx_ui_picture(&engine->clayUi, (OPXUIPicture){.texture = page->frame->texture, .slice = 3, .scale = 4})},
    }) {
        label(title, 28, GOLD);
        CLAY(CLAY_ID("List"), {
            .layout = {.sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)}, .childGap = 8, .layoutDirection = CLAY_TOP_TO_BOTTOM},
            .clip = {.vertical = true, .childOffset = Clay_GetScrollOffset()},
        }) {
            for (int i = 0; i < LANGUAGE_COUNT; i++) row(page, engine, i, input);
        }
        scroll_bar();
    }
}
