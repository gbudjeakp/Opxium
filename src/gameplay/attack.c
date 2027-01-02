#include "opxium/attack.h"

static float length_of(const OPXAttack* a, OPXAttackPhase phase) {
    return phase == OPX_ATTACK_WINDUP ? a->times.windup : phase == OPX_ATTACK_ACTIVE ? a->times.active
         : phase == OPX_ATTACK_RECOVERY ? a->times.recovery : 0.0f;
}

// Into the first phase from this one on that takes any time
static void enter(OPXAttack* a, OPXAttackPhase phase, float time) {
    while (phase != OPX_ATTACK_NONE && !(length_of(a, phase) > 0.0f))
        phase = phase == OPX_ATTACK_RECOVERY ? OPX_ATTACK_NONE : phase + 1;
    a->phase   = phase;
    a->time    = phase == OPX_ATTACK_NONE ? 0.0f : time;
    a->entered = true;
}

void opx_attack_start(OPXAttack* a, const OPXAttackTimes* times) {
    a->times = *times;
    a->touchCount = 0;
    enter(a, OPX_ATTACK_WINDUP, 0.0f);
}

void opx_attack_update(OPXAttack* a, float dt) {
    if (!(dt > 0.0f)) return;
    a->entered = false;
    if (a->phase == OPX_ATTACK_NONE) return;
    a->time += dt;
    const float length = length_of(a, a->phase);
    if (a->time >= length)   // what is left over goes on into the next phase, and no further
        enter(a, a->phase == OPX_ATTACK_RECOVERY ? OPX_ATTACK_NONE : a->phase + 1, a->time - length);
}

bool opx_attack_touch(OPXAttack* a, int who) {
    if (a->phase != OPX_ATTACK_ACTIVE) return false;
    for (int i = 0; i < a->touchCount; i++)
        if (a->touched[i] == who) return false;
    if (a->touchCount == OPX_ATTACK_TOUCHES) return false;
    a->touched[a->touchCount++] = who;
    return true;
}

bool opx_attack_busy(const OPXAttack* a) { return a->phase != OPX_ATTACK_NONE; }

void opx_attack_cancel(OPXAttack* a) {
    a->phase = OPX_ATTACK_NONE;
    a->time  = 0.0f;
}
