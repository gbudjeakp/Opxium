#ifndef OPXIUM_BRAIN_H
#define OPXIUM_BRAIN_H

#include "random.h"
#include "tilemap.h"

// The parts an enemy is made of: what it sees, hears and remembers, where it wants to go, whose
// turn it is to attack, and choosing what to do. Each works without the others, and none decides
// how your enemies behave: the numbers and the rules are yours.
//
//   if (opx_sense_sees(&eyes, map, foe->at, foe->facing, hero)) opx_memory_see(&foe->memory, hero);
//   opx_memory_update(&foe->memory, dt);
//
//   OPXSteer s = {0};
//   if (foe->memory.known) opx_steer_add(&s, opx_steer_circle(foe->at, foe->memory.at, 60, 1), 1);
//   opx_steer_add(&s, opx_steer_apart(foe->at, others, count, 24), 1.5f);
//   Vec2 move = vec2_scale(opx_steer_result(&s), foe->speed * dt);   // give it to opx_tilemap_move_box
//
// Ways round walls are in pathfinding.h, and for a crowd in flow.h.

// ── Senses ────────────────────────────────────────────────────────────────────

typedef struct {
    float   range;       // how far it sees, in world units
    float   angle;       // how wide, in radians, all of the cone: OPX_PI is half round. 0 is all round
    float   close;       // closer than this it notices whichever way it faces
    uint8_t walls;       // tile flags that stop sight: OPX_TILE_BLOCKED
} OPXSenses;

// `facing` can be of any length; (0, 0) is every way. `map` may be NULL: nothing in between.
bool opx_sense_sees(const OPXSenses* senses, const OPXTilemap* map, Vec2 from, Vec2 facing, Vec2 target);

// Sounds the game reports, for anyone to hear: steps, a broken pot, a shout
#define OPX_NOISES 32

typedef struct {
    Vec2  at;
    float loudness;   // how far it carries, in world units
    int   kind;       // whatever you like
    float age;        // seconds since
    int   id;         // 1 for the first ever, then 2, ...: to tell a new noise from one already heard
} OPXNoise;

typedef struct {
    OPXNoise noises[OPX_NOISES];   // the oldest makes room
    int      made;
} OPXWorldSenses;

void opx_sense_noise(OPXWorldSenses* world, Vec2 at, float loudness, int kind);
void opx_sense_update(OPXWorldSenses* world, float dt);   // once a frame; noises last half a second
// The noise heard best at this place that came after number `after` (keep heard.id, and give it the
// next time). `hearing` 1 is normal, 2 hears twice as far, 0 is deaf.
bool opx_sense_hears(const OPXWorldSenses* world, Vec2 from, float hearing, int after, OPXNoise* heard);

// Where someone was last seen
typedef struct {
    bool  known;
    Vec2  at;
    float age;           // seconds since; 0 while in sight
    float forgetAfter;   // seconds; 0 never forgets
} OPXMemory;

void opx_memory_see(OPXMemory* memory, Vec2 at);
void opx_memory_update(OPXMemory* memory, float dt);   // before opx_memory_see
void opx_memory_forget(OPXMemory* memory);

// ── Steering ──────────────────────────────────────────────────────────────────
// Each gives a direction, at most one unit long: how much it wants to go there. Add those you need
// with a weight; the result is at most one long too, so times a speed it is how to move.

typedef struct { Vec2 sum; } OPXSteer;

void opx_steer_add(OPXSteer* steer, Vec2 want, float weight);
Vec2 opx_steer_result(const OPXSteer* steer);

Vec2 opx_steer_seek(Vec2 from, Vec2 to);
Vec2 opx_steer_flee(Vec2 from, Vec2 danger, float safe);       // less the further away, none at `safe`
Vec2 opx_steer_arrive(Vec2 from, Vec2 to, float slow);         // slows down within `slow` of it
// Round a point at a distance: way 1 goes one way round, -1 the other, 0 only keeps the distance
Vec2 opx_steer_circle(Vec2 from, Vec2 center, float radius, float way);
// Away from the others within `room`. `others` may have `from` itself in it.
Vec2 opx_steer_apart(Vec2 from, const Vec2* others, int count, float room);
// Along points such as the middles of a path's tiles. `next` is which one it is going to, from 0; it
// is moved on within `reach` of each. (0, 0) at the end.
Vec2 opx_steer_path(Vec2 from, const Vec2* points, int count, int* next, float reach);
// Away from a wall that is less than `ahead` in front when going `heading`, along the side that is open
Vec2 opx_steer_walls(const OPXTilemap* map, Vec2 from, Vec2 heading, float ahead, uint8_t walls);

// ── Turns ─────────────────────────────────────────────────────────────────────
// At most `most` at a time may do something, so a crowd does not strike all at once.
//
//   OPXTokens strikes = {.most = 2};
//   if (wants_to_strike && opx_tokens_take(&strikes, foe->id)) ...   // true while it has one
//   opx_tokens_give(&strikes, foe->id);                              // done, hurt or dead

#define OPX_TOKENS 16

typedef struct {
    int most;              // up to OPX_TOKENS
    int count;
    int holders[OPX_TOKENS];
} OPXTokens;

bool opx_tokens_take(OPXTokens* tokens, int who);   // true if it has one now, also if it had already
void opx_tokens_give(OPXTokens* tokens, int who);
bool opx_tokens_has(const OPXTokens* tokens, int who);

// ── Choosing ──────────────────────────────────────────────────────────────────
// Your function says how good each action would be now; 0 or less is not possible.

#define OPX_CHOICES 64   // at most this many actions

typedef float (*OPXScoreFn)(void* game, int who, int action);

// The action (0 to actions - 1) with the best score, or -1 if none is possible. `spread` lets others
// have a chance: with 0.2 every action within 20% of the best may be taken, the better the likelier.
// rng NULL is the shared one.
int opx_choose(OPXScoreFn score, void* game, int who, int actions, float spread, OPXRandom* rng);

#endif // OPXIUM_BRAIN_H
