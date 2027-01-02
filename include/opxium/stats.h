#ifndef OPXIUM_STATS_H
#define OPXIUM_STATS_H

#include "random.h"
#include <stdbool.h>

// Numbers that describe someone: strength, health, gold. Each stat has a base value; gear, spells
// and other sources add to it or raise it by a percentage, and come off again by name. Levels grow
// with experience, and checks roll a stat against a difficulty with the odds known beforehand, so a
// game can show them ("Climb the wall: 65%").
//
//   OPXStats hero = {0};
//   opx_stat_set(&hero, "strength", 5);
//   opx_stat_set(&hero, "max_hp", 30);
//   opx_stat_set(&hero, "hp", 30);
//   opx_stat_limit_by(&hero, "hp", 0, "max_hp");          // hp stays between 0 and max_hp
//
//   opx_stat_modify(&hero, "strength", "iron sword", 3, 0);   // +3 while it is worn
//   opx_stat_modify(&hero, "max_hp", "iron sword", 0, 10);    // and +10%
//   opx_stat(&hero, "strength");                              // 8
//   opx_stat_unmodify(&hero, "iron sword");                   // taken off: both go
//
//   OPXCheck c = opx_check(NULL, opx_stat(&hero, "strength"), 10);   // c.chance 0.4, c.success ...
//
//   opx_stats_free(&hero);

typedef struct {
    char   name[32];
    double base;
    double min, max;        // used when limited
    char   maxStat[32];     // the top is another stat's value (hp up to max_hp), when set
    bool   limited;
} OPXStat;

typedef struct {
    char   stat[32];
    char   source[48];      // what gives it: "iron sword", "haste"
    double add;             // added to the base
    double percent;         // then the total is raised by this many percent (-50 halves it)
} OPXStatModifier;

// What to do when an effect is added that is there already (the same source on the same stat)
typedef enum {
    OPX_STACK_REFRESH,    // its time starts again
    OPX_STACK_EXTEND,     // the new time comes on top of what is left
    OPX_STACK_ADD,        // another beside it, up to `most`; then the one that ends first starts again
    OPX_STACK_KEEP,       // nothing, until it has ended
} OPXStacking;

struct OPXStats;
struct OPXEffect;
typedef void (*OPXEffectFn)(struct OPXStats* stats, const struct OPXEffect* effect, void* user);

// Something that wears off: see opx_effect_add
typedef struct OPXEffect {
    const char* source;       // "storm"; the engine keeps copies of both names
    const char* stat;         // what it changes; NULL for one that only ticks
    double      add, percent; // as opx_stat_modify
    double      seconds;      // how long; 0 until opx_effect_end
    bool        fades;        // comes back bit by bit instead of all at the end
    OPXStacking stacking;
    int         most;         // OPX_STACK_ADD: how many beside each other (0: no limit)
    double      tick;         // onTick is called every so many seconds
    OPXEffectFn onTick, onEnd;
    void*       user;
    int         clock;        // which opx_effects_update moves it: 0, or a number of yours for other time
} OPXEffect;

typedef struct OPXStats {
    OPXStat*         stats;
    int              count, capacity;
    OPXStatModifier* modifiers;
    int              modifierCount, modifierCapacity;
    struct OPXRunningEffect_* effects;
    int              effectCount, effectCapacity;
    bool             updatingEffects;
} OPXStats;

void   opx_stats_free(OPXStats* stats);

// A stat that does not exist yet is made by setting it; reading one that does not exist gives 0
void   opx_stat_set(OPXStats* stats, const char* name, double base);
double opx_stat_base(const OPXStats* stats, const char* name);
// The base with every modifier: (base + adds) * (1 + percents / 100), then kept inside its limits
double opx_stat(const OPXStats* stats, const char* name);
bool   opx_stat_has(const OPXStats* stats, const char* name);
// Adds to the base (take damage with a minus), kept inside the limits. Gives the new value.
double opx_stat_change(OPXStats* stats, const char* name, double amount);
void   opx_stat_limit(OPXStats* stats, const char* name, double min, double max);
void   opx_stat_limit_by(OPXStats* stats, const char* name, double min, const char* maxStat);

// Gear and effects. A source may change many stats; unmodify takes all of its changes off and
// says how many there were.
void   opx_stat_modify(OPXStats* stats, const char* stat, const char* source, double add, double percent);
int    opx_stat_unmodify(OPXStats* stats, const char* source);
bool   opx_stat_modified_by(const OPXStats* stats, const char* source);

// A limited stat only reads as less when its top comes down, and is back when the top is. This makes
// it really less: 15 of 15 stays 15 of 30. Effects do it when they begin and end.
void   opx_stats_settle(OPXStats* stats);

// Going through them all, for a character sheet
int         opx_stats_count(const OPXStats* stats);
const char* opx_stats_name(const OPXStats* stats, int index);

// ── Effects that run out ──────────────────────────────────────────────────────
// Poison, a blessing, a year of weakness: a change that ends by itself.
//
//   opx_effect_add(&hero, &(OPXEffect){.source = "storm", .stat = "max_hp", .percent = -50,
//                                      .seconds = 20, .fades = true});
//   opx_effect_add(&hero, &(OPXEffect){.source = "poison", .seconds = 6, .tick = 1, .onTick = hurt});
//   opx_effects_update(&hero, 0, dt);                     // every frame
//   if (opx_effect_left(&hero, "storm") > 0) ...          // seconds, for an icon
//
// An effect with a clock of its own can count days: add it with .clock = 1 and .seconds = 30, and
// call opx_effects_update(&hero, 1, daysThatPassed).

void   opx_effect_add(OPXStats* stats, const OPXEffect* effect);
// Moves every effect of this clock on: ticks, fades and ends them. A long dt gives every tick it has
// room for. The functions called may add and end effects.
void   opx_effects_update(OPXStats* stats, int clock, double dt);
double opx_effect_left(const OPXStats* stats, const char* source);    // the longest; 0 if there is none, INFINITY without end
int    opx_effect_count(const OPXStats* stats, const char* source);   // how many; NULL for all
int    opx_effect_end(OPXStats* stats, const char* source);           // cured: onEnd is called. How many there were.

// Into and out of a save. A function cannot be saved: `find`, if given, is called for each effect
// loaded, to put onTick, onEnd and user back by its source. Loading replaces the effects there are.
struct OPXSave;
typedef void (*OPXEffectFind)(OPXEffect* effect, void* data);
void   opx_effects_save(const OPXStats* stats, struct OPXSave* save, const char* prefix);
void   opx_effects_load(OPXStats* stats, const struct OPXSave* save, const char* prefix, OPXEffectFind find, void* data);

// Into and out of a save: each stat's base as "<prefix><name>". Modifiers are not kept; put the
// gear back on after loading.
void opx_stats_save(const OPXStats* stats, struct OPXSave* save, const char* prefix);
void opx_stats_load(OPXStats* stats, const struct OPXSave* save, const char* prefix);

// ── Experience and levels ─────────────────────────────────────────────────────
// Experience fills a level, the next level needs `growth` times as much again.

typedef struct {
    int    level;         // starts at 1
    double xp;            // gathered towards the next level
    double first;         // experience from level 1 to 2
    double growth;        // each level needs this many times the one before (1.5 is usual)
    int    maxLevel;      // 0 for no top
} OPXXp;

OPXXp    opx_xp_make(double firstLevelXp, double growth);
// Gives how many levels were gained (0 most of the time)
int      opx_xp_add(OPXXp* level, double xp);
double   opx_xp_needed(const OPXXp* level);   // for the whole of the current level
double   opx_xp_progress(const OPXXp* level);    // 0 to 1, for a bar

// ── Checks ────────────────────────────────────────────────────────────────────
// A skill against a difficulty. Equal gives an even chance, each point more or less moves it by 5%,
// and nothing is ever certain: 5% to 95%. A roll in the best tenth of the chance is a critical.

typedef struct {
    float chance;      // 0 to 1, known before rolling
    float roll;        // 0 to 1; below chance succeeds
    bool  success;
    bool  critical;    // a great success
} OPXCheck;

float    opx_check_chance(double skill, double difficulty);
OPXCheck opx_check(OPXRandom* rng, double skill, double difficulty);   // rng NULL: the shared one
OPXCheck opx_check_odds(OPXRandom* rng, float chance);                 // with a chance already known

#endif
