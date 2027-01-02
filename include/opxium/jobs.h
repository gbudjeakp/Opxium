#ifndef OPXIUM_JOBS_H
#define OPXIUM_JOBS_H

#include <stdbool.h>

// Work on every core of the computer. Good for many things of the same kind that do not touch each
// other: a thousand foes thinking, a map being made. The threads are started the first time.
//
//   static void think(int from, int to, void* data) {
//       Foe* foes = data;
//       for (int i = from; i < to; i++) foe_think(&foes[i]);   // writes only to foes[i]
//   }
//   opx_jobs_for(foeCount, 64, think, foes);                  // comes back when all are done
//
// A job may not use the engine, draw, play sounds, or use the shared random numbers (give each thing
// an OPXRandom of its own), and two jobs may not write to the same place.

typedef void (*OPXJobsFn)(int from, int to, void* data);
// Calls fn for the numbers 0 to count - 1, `batch` at a time (0: a good guess). Little work, or work
// asked for inside a job, is done on this thread.
void opx_jobs_for(int count, int batch, OPXJobsFn fn, void* data);

// One longer piece of work, while the game goes on:
//   OPXJob* job = opx_job_start(make_world, &world);
//   if (job && opx_job_done(job)) { opx_job_wait(job); job = NULL; use(&world); }
typedef struct OPXJob OPXJob;
OPXJob* opx_job_start(void (*fn)(void* data), void* data);   // NULL out of memory
bool    opx_job_done(const OPXJob* job);
void    opx_job_wait(OPXJob* job);      // until it is done, and frees it: call it once for every job

int  opx_jobs_threads(void);            // how many work at once, this one included
void opx_jobs_stop(void);               // the engine calls it at the end

#endif // OPXIUM_JOBS_H
