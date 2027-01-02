#ifndef OPXIUM_ACHIEVE_H
#define OPXIUM_ACHIEVE_H

#include "events.h"
#include <stdbool.h>

// Achievements. Kept with the player's saves, apart from any slot, and shown by the game; a shop such
// as Steam can be told too, through two functions you give.
//
//   static const OPXAchievement LIST[] = {
//       {.id = "first_blood", .title = "First blood", .event = "felled"},
//       {.id = "hunter", .title = "Hunter", .event = "felled", .need = 100},
//   };
//   opx_achievements_open(&ach, engine, LIST, 2);
//   ach.unlocked = show_it;                                   // once for each

typedef struct {
    const char* id;
    const char* title;
    const char* text;
    const char* event;    // an event that counts (events.h); NULL: only opx_achieve
    int         need;     // how often; 0 is 1
    bool        hidden;   // for your list: do not say what it is before it is done
} OPXAchievement;

struct OpxiumEngine;

typedef struct OPXAchievements {
    const OPXAchievement* list;
    int                   count;
    int*                  progress;
    struct OpxiumEngine*  engine;
    int                   listener;
    void (*unlocked)(const OPXAchievement* a, void* data);
    // For a shop: `set` is called with the progress each time it changes and, when the game starts,
    // for all that is done, in case the shop was away at the time
    void (*set)(const OPXAchievement* a, int progress, int need, void* data);
    void*                 data;       // given to both
} OPXAchievements;

// Reads what the player has, and listens to the events. The list is not copied.
bool opx_achievements_open(OPXAchievements* ach, struct OpxiumEngine* engine, const OPXAchievement* list, int count);
void opx_achievements_close(OPXAchievements* ach);
// Tells the shop all there is. Call it after giving `set`.
void opx_achievements_sync(OPXAchievements* ach);

void opx_achieve(OPXAchievements* ach, const char* id, int amount);   // moves it on by this much
bool opx_achieved(const OPXAchievements* ach, const char* id);
int  opx_achievement_progress(const OPXAchievements* ach, const char* id);

#endif // OPXIUM_ACHIEVE_H
