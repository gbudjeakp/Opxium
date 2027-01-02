#ifndef OPXIUM_QUEST_H
#define OPXIUM_QUEST_H

#include "events.h"
#include <stdbool.h>

// Quests: goals that listen to the game's events (events.h), count, and may need other quests first.
// What counts, and what the reward is, is up to the game.
//
//   static int is_wolf(const char* event, const void* data, int quest, int goal, void* game) {
//       return ((const Foe*)data)->kind == WOLF;              // how much it counts for; 0 is not at all
//   }
//   static const OPXQuestDef QUESTS[] = {
//       {.id = "wolves", .title = "Wolves at the gate", .goals = {
//           {.text = "Fell wolves", .event = "felled", .need = 5, .counts = is_wolf},
//           {.text = "Tell the elder", .event = "talked_elder"}}, .inOrder = true},
//       {.id = "den", .title = "The den", .after = {"wolves"}, .goals = {{.text = "Find it", .event = "den_found"}}},
//   };
//   opx_quests_init(&quests, QUESTS, 2, game);
//   quests.changed = on_quest;                                // rewards, sounds, a message
//   opx_quests_listen(&quests, &engine->events);              // from now on opx_emit moves them along
//   opx_quests_start(&quests, "wolves");

#define OPX_QUEST_GOALS 8
#define OPX_QUEST_AFTER 4

typedef int (*OPXGoalFn)(const char* event, const void* data, int quest, int goal, void* game);

typedef struct {
    const char* text;
    const char* event;     // the name given to opx_emit; NULL: only opx_quests_add moves it
    int         need;      // how many; 0 is 1
    OPXGoalFn   counts;    // NULL: each event counts for 1
    bool        optional;  // the quest can be done without it
} OPXGoal;

typedef struct {
    const char* id;
    const char* title;
    const char* text;
    OPXGoal     goals[OPX_QUEST_GOALS];   // up to the first without a text
    const char* after[OPX_QUEST_AFTER];   // ids of quests that must be done before it can start
    bool        inOrder;   // one goal at a time, the first not done yet
    bool        byItself;  // starts as soon as what it needs is done
    bool        again;     // can be started again when it is done or failed
} OPXQuestDef;

typedef enum { OPX_QUEST_LOCKED, OPX_QUEST_READY, OPX_QUEST_ACTIVE, OPX_QUEST_DONE, OPX_QUEST_FAILED } OPXQuestState;

typedef struct OPXQuests {
    const OPXQuestDef* defs;
    int                count;
    void*              game;
    struct OPXQuestNow_* now;
    OPXEvents*         events;
    int                listener;
    // Called when a quest becomes ready, starts, is done or fails (goal is -1), or when a goal moved on
    void (*changed)(struct OPXQuests* quests, int quest, int goal, void* game);
} OPXQuests;

// The definitions are not copied. Prints a mistake (an `after` that is no quest) and goes on.
bool opx_quests_init(OPXQuests* quests, const OPXQuestDef* defs, int count, void* game);
void opx_quests_free(OPXQuests* quests);     // also stops listening
void opx_quests_listen(OPXQuests* quests, OPXEvents* events);

int           opx_quests_find(const OPXQuests* quests, const char* id);   // -1 if there is none
OPXQuestState opx_quest_state(const OPXQuests* quests, const char* id);
bool          opx_quests_start(OPXQuests* quests, const char* id);        // false if it is not ready
void          opx_quests_fail(OPXQuests* quests, const char* id);
void          opx_quests_finish(OPXQuests* quests, const char* id);       // done at once, whatever its goals
// Moves a goal by hand, also back. Only while the quest is active (and with inOrder, its turn).
void          opx_quests_add(OPXQuests* quests, const char* id, int goal, int amount);
void          opx_quests_event(OPXQuests* quests, const char* event, const void* data);   // without opx_on

int  opx_goal_count(const OPXQuestDef* def);
int  opx_goal_progress(const OPXQuests* quests, int quest, int goal);
int  opx_goal_need(const OPXQuests* quests, int quest, int goal);
bool opx_goal_done(const OPXQuests* quests, int quest, int goal);
bool opx_goal_open(const OPXQuests* quests, int quest, int goal);   // counts now: active, and its turn

// Into and out of a save, under a group called "quests". Kept by id, so quests can be added later.
struct OPXSave;
void opx_quests_save(const OPXQuests* quests, struct OPXSave* save);
void opx_quests_load(OPXQuests* quests, const struct OPXSave* save);

#endif // OPXIUM_QUEST_H
