#ifndef OPXIUM_STORY_H
#define OPXIUM_STORY_H

#include "stats.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Stories, conversations and text adventures written in a plain text file, kept apart from the
// code. A story is passages; each shows some lines and offers choices, and a choice leads to another
// passage. Numbers remember what happened (gold, met_elder), and choices can need them, change
// them, or roll a stat against a difficulty. Save the file while the game runs and the passage on
// screen is shown again from the new text.
//
//   // assets/story/village.story
//   == start
//   The village is quiet. You have {gold} gold.
//   @Elder: Back again?
//   if met_elder: @Elder: You know the way by now.
//   ~ met_elder = 1
//   * Ask about the road -> road
//   * Buy a sword [if gold >= 10] [~ gold -= 10, sword = 1] -> start
//   * Bribe the guard [needs gold >= 50] -> gate
//   * Climb the wall [check strength vs 12] -> over else fell
//   * Rest [once] [~ hp = max_hp] -> start
//
//   == fell
//   You slip and land in the mud.
//   ~ hp -= 3
//   -> start
//
// The parts of a file:
//   == name             a passage begins. The first one in the file is where the story starts.
//   text                a line to show. {expression} puts a value in it: {gold}, {hp * 2}.
//   @Speaker: text      a line someone says
//   ~ a = 1, b += 2     changes numbers (= += -= *= /=) as the passage is reached
//   ! walk elder 3 4    something for the game to do (see opx_story_use_commands)
//   -> name             goes on to another passage at once; "-> END" ends the story
//   if cond: ...        any of the lines above, only when cond is true
//   * text -> name      a choice. Before the arrow, in square brackets, any of:
//       [if cond]          only offered when cond is true
//       [needs cond]       always shown, but can only be taken when cond is true
//       [~ changes]        made when it is taken
//       [check skill vs difficulty]  rolls (see opx_check in stats.h): "-> won else lost"
//       [once]             can be taken only once
//   // text             a note for the writer, never shown
//
// Conditions and values: numbers, names, + - * / %, == != < <= > >=, and or not, ( ),
// true false, random(lo, hi), min(a, b), max(a, b). A name is a number the story keeps, or a stat
// of the OPXStats given with opx_story_use_stats (changing it changes its base), or a passage's
// name: how many times it was reached. "check" is 1 after a check that passed, 0 after one that
// failed. A name never set is 0.
//
//   OPXStory* story = opx_story_open(engine, "story/village.story");
//   opx_story_use_stats(story, &hero);
//   each frame:  opx_story_reload_if_changed(story);  opx_ui_story(story);   (see widgets.h)

typedef struct OPXStory OPXStory;

typedef struct {
    const char* speaker;   // NULL when no one in particular says it
    const char* text;
} OPXStoryLine;

typedef struct {
    const char* text;
    bool        enabled;   // false when its [needs] is not met
    const char* needs;     // the condition it needs, to show why it is locked; NULL if none
    float       chance;    // 0 to 1 for a choice with a check, -1 for one without
} OPXStoryChoice;

struct OpxiumEngine;

// From a file in the game's assets/ folder
OPXStory* opx_story_open(struct OpxiumEngine* engine, const char* relative);
// From any file path
OPXStory* opx_story_load(const char* path);
// From text in memory; name is used in messages about mistakes
OPXStory* opx_story_parse(const char* text, const char* name);
void      opx_story_free(OPXStory* story);
// The mistakes found in the last load or reload, or "" (also printed when found)
const char* opx_story_error(const OPXStory* story);

// Names that are stats are read from and changed in these; the story keeps the rest itself
void opx_story_use_stats(OPXStory* story, OPXStats* stats);
// Rolls for checks with this instead of the shared random numbers
void opx_story_use_random(OPXStory* story, OPXRandom* rng);

// The lines that begin with ! are handed to this as their passage is reached, with the values of {...}
// put in. Not again when the file is reloaded or a save is loaded. `data` is copied, `size` bytes of
// it (at most 64). opx_cut_from_story in cutscene.h makes steps of them.
void opx_story_use_commands(OPXStory* story, void (*fn)(const char* command, void* data), const void* data, size_t size);

// What to show now
int            opx_story_line_count(const OPXStory* story);
OPXStoryLine   opx_story_line(const OPXStory* story, int index);
int            opx_story_choice_count(const OPXStory* story);
OPXStoryChoice opx_story_choice(const OPXStory* story, int index);
const char*    opx_story_passage(const OPXStory* story);   // the name of the passage on screen
bool           opx_story_ended(const OPXStory* story);
// The result of the check in the last choice; false when it had none
bool           opx_story_last_check(const OPXStory* story, OPXCheck* out);

// Takes a choice: its changes, its check, then the passage it leads to. False if it cannot be taken.
bool opx_story_choose(OPXStory* story, int index);
// Shows a passage by name. False if there is none with that name.
bool opx_story_go(OPXStory* story, const char* passage);
// Forgets every number and starts from the first passage
void opx_story_restart(OPXStory* story);

double opx_story_get(const OPXStory* story, const char* name);
void   opx_story_set(OPXStory* story, const char* name, double value);
// Works out a condition or value written as in the file
double opx_story_eval(OPXStory* story, const char* expression);

// Reads the file again if it changed since it was loaded, and shows the passage on screen again
// from the new text (the numbers go back to what they were when it was reached). A file with
// mistakes is not used: the old story stays. True if it was reloaded.
bool opx_story_reload_if_changed(OPXStory* story);

// Into and out of a save, under "<prefix>...": the passage on screen and every number
struct OPXSave;
void opx_story_save(const OPXStory* story, struct OPXSave* save, const char* prefix);
bool opx_story_load_save(OPXStory* story, const struct OPXSave* save, const char* prefix);

#endif
