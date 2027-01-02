#include "opxium/touch.h"

#define STILL     12.0f   // pixels a finger may move and still tap
#define TAP_TIME  0.3f
#define HOLD_TIME 0.5f
#define TWICE     0.35f
#define SWIPE     50.0f

void opx_touch_point(OPXTouch* t, int id, Vec2 at, bool down) {
    int use = -1;
    for (int i = 0; i < OPX_TOUCH_FINGERS; i++) {
        if ((t->fingers[i].down || t->fingers[i].was) && t->fingers[i].id == id) { use = i; break; }
        if (use < 0 && !t->fingers[i].down && !t->fingers[i].was) use = i;
    }
    if (use < 0 || (!down && !t->fingers[use].down)) return;
    if (!t->fingers[use].down) {   // it comes down
        t->fingers[use].id = id;
        t->fingers[use].taken = t->fingers[use].moved = t->fingers[use].was = false;
        t->fingers[use].from = t->fingers[use].before = at;
        t->fingers[use].age = 0;
    }
    t->fingers[use].down = down;
    t->fingers[use].at = at;
    if (vec2_dist(at, t->fingers[use].from) > STILL) t->fingers[use].moved = true;
}

void opx_touch_mouse(OPXTouch* t, const OPXRawInput* raw) {
    opx_touch_point(t, -1, raw->mousePosition, raw->mouse[GLFW_MOUSE_BUTTON_LEFT]);
}

void opx_touch_update(OPXTouch* t, float dt) {
    t->tapped = t->doubleTapped = t->held = t->dragging = false;
    t->swipe = t->drag = vec2(0, 0);
    t->zoom = 1;
    t->sinceTap += dt;
    int two[2] = {-1, -1}, count = 0;
    for (int i = 0; i < OPX_TOUCH_FINGERS; i++) {
        if (!t->fingers[i].down || t->fingers[i].taken) continue;
        if (count < 2) two[count] = i;
        count++;
    }
    if (count > 1) t->many = true;
    if (count == 1 && !t->many) {
        const int f = two[0];
        t->fingers[f].age += dt;
        if (t->fingers[f].moved) {
            t->dragging = true;
            t->drag = vec2_sub(t->fingers[f].at, t->fingers[f].before);
            t->at = t->fingers[f].at;
        } else if (t->fingers[f].age >= HOLD_TIME && !t->told) {
            t->held = t->told = true;
            t->at = t->fingers[f].at;
        }
    } else if (count == 2 && t->fingers[two[0]].was && t->fingers[two[1]].was) {
        const int a = two[0], b = two[1];
        const Vec2 now = vec2_scale(vec2_add(t->fingers[a].at, t->fingers[b].at), 0.5f);
        const Vec2 before = vec2_scale(vec2_add(t->fingers[a].before, t->fingers[b].before), 0.5f);
        const float wide = vec2_dist(t->fingers[a].before, t->fingers[b].before);
        if (wide > 1) t->zoom = vec2_dist(t->fingers[a].at, t->fingers[b].at) / wide;
        t->zoomAt = now;
        t->drag = vec2_sub(now, before);
        t->dragging = true;
    }
    for (int i = 0; i < OPX_TOUCH_FINGERS; i++) {
        if (!t->fingers[i].down && t->fingers[i].was && !t->fingers[i].taken && !t->many && !t->told) {   // it left
            const Vec2 went = vec2_sub(t->fingers[i].at, t->fingers[i].from);
            t->at = t->fingers[i].at;
            if (!t->fingers[i].moved && t->fingers[i].age < TAP_TIME) {
                t->tapped = true;
                t->doubleTapped = t->sinceTap < TWICE && vec2_dist(t->lastTap, t->at) < STILL * 2;
                t->sinceTap = t->doubleTapped ? TWICE : 0;   // a third is the first of two again
                t->lastTap = t->at;
            } else if (t->fingers[i].age < TAP_TIME && vec2_len(went) > SWIPE) t->swipe = went;
        }
        t->fingers[i].before = t->fingers[i].at;
        t->fingers[i].was = t->fingers[i].down;
    }
    if (count == 0) t->many = t->told = false;
}

Vec2 opx_touch_stick(OPXTouch* t, OPXTouchStick* s, OPXRect area, float reach) {
    for (int i = 0; i < OPX_TOUCH_FINGERS; i++) {
        if (!t->fingers[i].down) continue;
        const Vec2 at = t->fingers[i].at;
        if (!s->on && !t->fingers[i].was && !t->fingers[i].taken && at.x >= area.x && at.y >= area.y && at.x < area.x + area.w && at.y < area.y + area.h) {
            *s = (OPXTouchStick){true, t->fingers[i].id, at, at};
            t->fingers[i].taken = true;
        }
        if (!s->on || t->fingers[i].id != s->id) continue;
        Vec2 pull = vec2_scale(vec2_sub(at, s->middle), 1.0f / (reach > 1 ? reach : 1));
        if (vec2_len(pull) > 1) pull = vec2_norm(pull);
        s->thumb = vec2_add(s->middle, vec2_scale(pull, reach));
        return pull;
    }
    s->on = false;
    return vec2(0, 0);
}
