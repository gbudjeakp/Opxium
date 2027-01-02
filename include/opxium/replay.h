#ifndef OPXIUM_REPLAY_H
#define OPXIUM_REPLAY_H

#include "input.h"

// Records all input, frame by frame, and plays it again: to show a bug to someone else, or as a test.
// From the command line, without a change to the game:
//
//   OPXIUM_RECORD=bug.opxr ./my-game          play, and quit
//   OPXIUM_REPLAY=bug.opxr ./my-game          the same again; the game quits at the end
//   OPXIUM_REPLAY=walk.opxr OPXIUM_SCREENSHOT=new.png OPXIUM_SCREENSHOT_FRAME=300 OPXIUM_GOLDEN=good.png ./my-game
//                                             and compares the picture of frame 300 with good.png. If they
//                                             differ the program ends with an error; the first time it makes it
//
// Frame times are in it, and the shared random numbers (opx_rand_int and so on) start the same. What a
// game takes from elsewhere, such as the date or an OPXRandom made from the time, is not.

typedef struct OPXReplay OPXReplay;
struct OpxiumEngine;

bool opx_replay_record(struct OpxiumEngine* engine, const char* path);   // from the next frame on
bool opx_replay_play(struct OpxiumEngine* engine, const char* path);
void opx_replay_stop(struct OpxiumEngine* engine);      // ends either
bool opx_replay_playing(const struct OpxiumEngine* engine);

// By hand, without an engine
OPXReplay* opx_replay_open(const char* path, bool record);   // NULL if it cannot
bool       opx_replay_frame(OPXReplay* r, OPXRawInput* raw, float* dt);   // writes them, or fills them in; false at the end
void       opx_replay_close(OPXReplay* r);

// How much two pictures (PNG) differ: 0 the same, 1 as much as can be. Less than 0 if one cannot be read or
// they are not of one size.
float opx_picture_difference(const char* a, const char* b);

#endif // OPXIUM_REPLAY_H
