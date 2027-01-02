#ifndef OPXIUM_ATTACK_H
#define OPXIUM_ATTACK_H

#include <stdbool.h>

// The time an attack takes, and whom it has touched. How much it hurts, and what a parry is, stays
// with the game.
//
//   static const OPXAttackTimes SLASH = {.windup = 0.2f, .active = 0.1f, .recovery = 0.3f};
//   if (opx_action_buffered(input, "attack", 0.15f) && !opx_attack_busy(&a)) {
//       opx_action_use(input, "attack");            // this press has been answered
//       opx_attack_start(&a, &SLASH);
//   }
//   opx_attack_update(&a, dt);
//   if (a.phase == OPX_ATTACK_ACTIVE)
//       for each foe under the blade
//           if (opx_attack_touch(&a, foe->id)) hurt(foe);      // once for each swing
//
// With the art: opx_art_stretch makes its frames last as long as the phases.

#define OPX_ATTACK_TOUCHES 64   // others a swing can touch; no more than these are hit

typedef struct { float windup, active, recovery; } OPXAttackTimes;   // seconds

typedef enum {
    OPX_ATTACK_NONE,
    OPX_ATTACK_WINDUP,
    OPX_ATTACK_ACTIVE,
    OPX_ATTACK_RECOVERY,
} OPXAttackPhase;

typedef struct {
    OPXAttackTimes times;
    OPXAttackPhase phase;
    float          time;      // seconds in this phase
    bool           entered;   // this phase began with the last update (or the start)
    int            touched[OPX_ATTACK_TOUCHES];
    int            touchCount;
} OPXAttack;

void opx_attack_start(OPXAttack* attack, const OPXAttackTimes* times);   // also over one that is going on
// However long dt is, every phase with any length is there for at least one update, so a slow
// computer never skips the blow
void opx_attack_update(OPXAttack* attack, float dt);
bool opx_attack_touch(OPXAttack* attack, int who);    // true the first time in this swing, while it is active
bool opx_attack_busy(const OPXAttack* attack);
void opx_attack_cancel(OPXAttack* attack);

#endif // OPXIUM_ATTACK_H
