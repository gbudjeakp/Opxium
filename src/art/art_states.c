#include "opxium/art.h"
#include <stdio.h>
#include <string.h>

// Which animation may follow which; see "States" in art.h

static int find(const OPXArtMachine* m, const char* name) {
    for (int i = 0; name && i < m->stateCount; i++)
        if (strcmp(m->states[i].name, name) == 0) return i;
    return -1;
}

OPXArtMachine opx_art_machine(const OPXArtState* states, int stateCount, const OPXArtChange* changes, int changeCount) {
    OPXArtMachine m = {states, stateCount, changes, changeCount, 0, false};
    // A name that is spelled wrong would otherwise only ever say no
    for (int i = 0; i < stateCount; i++)
        if (states[i].next && find(&m, states[i].next) < 0)
            fprintf(stderr, "[Opxium Art] State \"%s\" goes to \"%s\", which is not in the table\n", states[i].name, states[i].next);
    for (int i = 0; i < changeCount; i++) {
        if (changes[i].from && find(&m, changes[i].from) < 0)
            fprintf(stderr, "[Opxium Art] A change from \"%s\", which is not in the table of states\n", changes[i].from);
        if (find(&m, changes[i].to) < 0)
            fprintf(stderr, "[Opxium Art] A change to \"%s\", which is not in the table of states\n", changes[i].to ? changes[i].to : "");
    }
    return m;
}

static void enter(OPXArtMachine* m, OPXArtPlayer* p, int state, bool inStep) {
    const OPXArtState* s = &m->states[state];
    const char* clip = s->clip ? s->clip : s->name;
    const int step = p->step;
    const float time = p->time;
    m->current = state;
    m->playing = p->art != NULL;
    if (s->once) opx_art_play_once(p, p->art, clip);
    else opx_art_play(p, p->art, clip);
    opx_art_restart(p);   // also when two states share a clip
    p->stretchCount = 0;
    if (inStep && p->count > 0) {
        p->step = step % p->count;
        p->time = time;
        p->started = true;
    }
}

static const OPXArtChange* allowed(const OPXArtMachine* m, const OPXArtPlayer* p, int to) {
    for (int i = 0; i < m->changeCount; i++) {
        const OPXArtChange* c = &m->changes[i];
        if (find(m, c->to) != to) continue;
        if (c->from ? find(m, c->from) != m->current : m->current == to) continue;
        if (!c->after || (strcmp(c->after, "end") == 0 ? p->finished : opx_art_passed(p, c->after))) return c;
    }
    return NULL;
}

bool opx_art_may(const OPXArtMachine* m, const OPXArtPlayer* p, const char* state) {
    const int to = find(m, state);
    return to >= 0 && (to == m->current || allowed(m, p, to));
}

bool opx_art_ask(OPXArtMachine* m, OPXArtPlayer* p, const char* state) {
    const int to = find(m, state);
    if (to < 0) {
        fprintf(stderr, "[Opxium Art] There is no state \"%s\"\n", state ? state : "");
        return false;
    }
    if (!m->playing) enter(m, p, m->current, false);
    const OPXArtChange* change = allowed(m, p, to);
    if (change) enter(m, p, to, change->inStep);
    return to == m->current;
}

void opx_art_force(OPXArtMachine* m, OPXArtPlayer* p, const char* state) {
    const int to = find(m, state);
    if (to >= 0) enter(m, p, to, false);
}

void opx_art_machine_update(OPXArtMachine* m, OPXArtPlayer* p, float dt) {
    if (m->stateCount < 1) return;
    if (!m->playing) enter(m, p, m->current, false);
    // The end was shown for its time; the last update said so, and the game has had its say since
    if (p->finished && m->states[m->current].next) {
        const int next = find(m, m->states[m->current].next);
        if (next >= 0) enter(m, p, next, false);
    }
    opx_art_update(p, dt);
}

const char* opx_art_state(const OPXArtMachine* m) {
    return m->current >= 0 && m->current < m->stateCount ? m->states[m->current].name : "";
}
