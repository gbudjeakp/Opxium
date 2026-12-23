#include "opxium/events.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct OPXListener_ {
    int        id;
    char       name[48];
    OPXEventFn fn;
    void*      user;
    bool       gone;   // taken off while events were being sent; tidied up after
};

int opx_on(OPXEvents* ev, const char* name, OPXEventFn fn, void* user) {
    if (!ev || !name || !fn) return 0;
    if (ev->count == ev->capacity) {
        int bigger = ev->capacity ? ev->capacity * 2 : 16;
        struct OPXListener_* grown = realloc(ev->listeners, sizeof(*grown) * (size_t)bigger);
        if (!grown) return 0;
        ev->listeners = grown;
        ev->capacity = bigger;
    }
    struct OPXListener_* l = &ev->listeners[ev->count++];
    memset(l, 0, sizeof(*l));
    l->id = ++ev->nextId;
    snprintf(l->name, sizeof(l->name), "%s", name);
    l->fn = fn;
    l->user = user;
    return l->id;
}

static void tidy(OPXEvents* ev) {
    int kept = 0;
    for (int i = 0; i < ev->count; i++)
        if (!ev->listeners[i].gone) ev->listeners[kept++] = ev->listeners[i];
    ev->count = kept;
}

void opx_off(OPXEvents* ev, int id) {
    if (!ev) return;
    for (int i = 0; i < ev->count; i++)
        if (ev->listeners[i].id == id) ev->listeners[i].gone = true;
    if (!ev->emitting) tidy(ev);
}

int opx_emit(OPXEvents* ev, const char* name, const void* data) {
    if (!ev || !name) return 0;
    int heard = 0;
    ev->emitting++;
    int count = ev->count;   // listeners added by a listener start with the next event
    for (int i = 0; i < count; i++) {
        struct OPXListener_* l = &ev->listeners[i];
        if (l->gone || (strcmp(l->name, name) != 0 && strcmp(l->name, "*") != 0)) continue;
        OPXEventFn fn = l->fn;
        void* user = l->user;
        fn(name, data, user);   // may add listeners, which can move the array
        heard++;
    }
    if (--ev->emitting == 0) tidy(ev);
    return heard;
}

void opx_events_free(OPXEvents* ev) {
    if (!ev) return;
    free(ev->listeners);
    memset(ev, 0, sizeof(*ev));
}

// ── State machines ────────────────────────────────────────────────────────────

OPXStateMachine opx_states(int first) { return (OPXStateMachine){first, first, 0.0f, true}; }

void opx_state_go(OPXStateMachine* sm, int state) {
    if (sm->state == state) return;
    sm->previous = sm->state;
    sm->state = state;
    sm->time = 0.0f;
    sm->fresh = true;
}

void opx_state_restart(OPXStateMachine* sm) {
    sm->previous = sm->state;
    sm->time = 0.0f;
    sm->fresh = true;
}

bool  opx_state_entered(const OPXStateMachine* sm) { return sm->fresh; }
float opx_state_time(const OPXStateMachine* sm) { return sm->time; }
bool  opx_state_is(const OPXStateMachine* sm, int state) { return sm->state == state; }

void opx_state_update(OPXStateMachine* sm, float dt) {
    if (sm->fresh) sm->fresh = false;
    else sm->time += dt;
}
