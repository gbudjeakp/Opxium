#include "opxium/popup.h"
#include "opxium/shortcuts.h"
#include "opxium/engine.h"
#include "opxium/random.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

void opx_popup(OpxiumEngine* engine, Vec3 at, const char* text, const OPXPopupStyle* style) {
    if (!text || !*text) return;
    if (engine->popupCount == OPX_MAX_POPUPS) memmove(engine->popups, engine->popups + 1, sizeof(OPXPopup) * (size_t)--engine->popupCount);
    OPXPopup* p = &engine->popups[engine->popupCount++];
    *p = (OPXPopup){.at = at, .style = style ? *style : (OPXPopupStyle){0}};
    snprintf(p->text, sizeof(p->text), "%s", text);
    if (p->style.color == 0) p->style.color = 0xFFFFFF;
    if (p->style.size <= 0) p->style.size = 20;
    if (p->style.seconds <= 0) p->style.seconds = 0.8f;
    if (p->style.rise == 0) p->style.rise = 36;
    // To either side in turn, without touching the game's random numbers
    p->side = p->style.spread * (float)((engine->popupsMade++ * 7) % 5 - 2) * 0.5f;
}

void opx_popups_update(OpxiumEngine* engine, float dt) {
    int kept = 0;
    for (int i = 0; i < engine->popupCount; i++) {
        OPXPopup p = engine->popups[i];
        p.age += dt;
        if (p.age < p.style.seconds) engine->popups[kept++] = p;
    }
    engine->popupCount = kept;
}

static void draw_in(OpxiumEngine* engine, const OPXCamera* cam, OPXRect part) {
    for (int i = 0; i < engine->popupCount; i++) {
        const OPXPopup* p = &engine->popups[i];
        const float t = p->age / p->style.seconds, left = 1.0f - t;
        const float size = roundf(p->style.size * (t < 0.12f ? 0.7f + 2.5f * t : 1.0f));   // pops out, then rises more and more slowly
        const float alpha = 255.0f * opx_clamp01(left * 3.0f);
        const int length = (int)strlen(p->text);
        Vec2 at = opx_camera_world_to_screen(cam, p->at);
        if (engine->viewCount > 1 && (at.x < 0 || at.y < 0 || at.x > part.w || at.y > part.h)) continue;
        at = vec2(at.x + part.x, at.y + part.y);
        const float x = roundf(at.x + p->side - opx_uirender_text_width(&engine->uiRenderer, p->text, length, size) * 0.5f);
        const float y = roundf(at.y - size - p->style.rise * (1.0f - left * left));
        const float dark[4] = {0, 0, 0, alpha * 0.8f};
        const float color[4] = {(float)((p->style.color >> 16) & 0xFF), (float)((p->style.color >> 8) & 0xFF), (float)(p->style.color & 0xFF), alpha};
        opx_uirender_text_font(&engine->uiRenderer, p->style.font, x + 1, y + 2, size, 0, p->text, length, dark);
        opx_uirender_text_font(&engine->uiRenderer, p->style.font, x, y, size, 0, p->text, length, color);
    }
}

void opx_popups_draw(OpxiumEngine* engine) {
    if (engine->viewCount < 2) { draw_in(engine, &engine->camera, (OPXRect){0, 0, 0, 0}); return; }
    for (int v = 0; v < engine->viewCount; v++) draw_in(engine, &engine->views[v].camera, opx_view_rect(engine, v));
}
