#ifndef OPXIUM_EVENTS_H
#define OPXIUM_EVENTS_H

#include <stdbool.h>
#include <stdint.h>

// ── Events ────────────────────────────────────────────────────────────────────
// Parts of a game telling each other that something happened without knowing about each other:
// the coin code says "coin_taken", and the score, the sound and the achievements each listen.
// The engine has one set for the whole game, engine->events.
//
//   static void add_score(const char* name, const void* data, void* user) { score += *(const int*)data; }
//   opx_on(&engine->events, "coin_taken", add_score, NULL);
//   int value = 10;
//   opx_emit(&engine->events, "coin_taken", &value);   // add_score runs now

typedef void (*OPXEventFn)(const char* name, const void* data, void* user);

typedef struct {
    struct OPXListener_* listeners;
    int                  count, capacity;
    int                  nextId;
    int                  emitting;   // listeners added or removed while one runs wait until it ends
} OPXEvents;

// Gives a number for opx_off. A listener for "*" hears every event.
int  opx_on(OPXEvents* events, const char* name, OPXEventFn fn, void* user);
void opx_off(OPXEvents* events, int id);
// Every listener of the name, in the order they were added. Gives how many there were.
int  opx_emit(OPXEvents* events, const char* name, const void* data);
void opx_events_free(OPXEvents* events);

// ── State machines ────────────────────────────────────────────────────────────
// What something is doing now (idle, chasing, attacking), how long it has been doing it, and
// whether it just started. States are numbers you choose.
//
//   enum { IDLE, CHASE, ATTACK };
//   OPXStateMachine ai = opx_states(IDLE);
//   switch (ai.state) {
//   case CHASE:
//       if (opx_state_entered(&ai)) opx_sound_play_once(audio, growl);
//       if (opx_state_time(&ai) > 5) opx_state_go(&ai, IDLE);   // gave up
//       break;
//   ...
//   }
//   opx_state_update(&ai, dt);

typedef struct {
    int   state, previous;
    float time;      // seconds in this state
    bool  fresh;     // changed since the last update
} OPXStateMachine;

OPXStateMachine opx_states(int first);
// Changes now; going to the state it is in already does nothing (use opx_state_restart for that)
void  opx_state_go(OPXStateMachine* sm, int state);
void  opx_state_restart(OPXStateMachine* sm);
// True from a change until the next update: the moment to start a sound or an animation
bool  opx_state_entered(const OPXStateMachine* sm);
float opx_state_time(const OPXStateMachine* sm);
bool  opx_state_is(const OPXStateMachine* sm, int state);
void  opx_state_update(OPXStateMachine* sm, float dt);

#endif
