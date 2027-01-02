#ifndef OPXIUM_CLOCK_H
#define OPXIUM_CLOCK_H

#include <stdbool.h>

// The game's own calendar: how long its hours, days, months and years are, and things that are due.
// Time is a number of days since the start: 0 is the first midnight, 1.5 noon of the second day.
//
//   OPXClock clock = opx_clock_make(24, 30, 12);          // hours, days in a month, months in a year
//   clock.daysPerSecond = 1.0 / 600;                      // a day in ten minutes
//   clock.time = 0.25;                                    // six in the morning
//   opx_clock_every(&clock, 1, grow_crops, farm);         // every midnight
//   opx_clock_at(&clock, clock.time + 3, letter_arrives, NULL);
//
//   opx_clock_update(&clock, dt);
//   opx_clock_skip(&clock, 8.0 / 24);                     // sleep: all that was due in between happens
//   OPXDate now = opx_clock_date(&clock);                 // now.day, now.hour ...
//
// Save clock.time, and ask for what is due again after loading: opx_clock_every keeps to the
// calendar and not to when it was asked for, so the crops still grow at midnight.

// `when` is the time it was due, which is also clock->time while this runs
struct OPXClock;
typedef void (*OPXClockFn)(struct OPXClock* clock, double when, void* data);

typedef struct OPXClock {
    double time;              // days since the start
    double daysPerSecond;
    bool   paused;
    int    minutesPerHour, hoursPerDay, daysPerMonth, monthsPerYear;
    const char* const* seasons;   // names, sharing the year equally; NULL for none
    int    seasonCount;
    struct OPXClockDue_* due;
    int    dueCount, dueCapacity, nextId;
} OPXClock;

typedef struct {
    int year, month, day;     // from 1
    int hour, minute;         // from 0
    int season;               // from 0; -1 without seasons
} OPXDate;

OPXClock opx_clock_make(int hoursPerDay, int daysPerMonth, int monthsPerYear);   // 60 minutes, a day in 24 real minutes
void     opx_clock_free(OPXClock* clock);

void     opx_clock_update(OPXClock* clock, float dt);      // does nothing while paused
void     opx_clock_skip(OPXClock* clock, double days);     // also while paused

OPXDate     opx_clock_date(const OPXClock* clock);
double      opx_clock_when(const OPXClock* clock, int year, int month, int day, int hour);   // the other way round
const char* opx_clock_season(const OPXClock* clock);       // "" without seasons

// Once, at a time. Gives a number for opx_clock_cancel, or 0 if that time has passed.
int  opx_clock_at(OPXClock* clock, double when, OPXClockFn fn, void* data);
// Every so many days: at each whole number of them since the start. What is skipped is not left
// out: after three days it has been called three times, in order with everything else.
int  opx_clock_every(OPXClock* clock, double days, OPXClockFn fn, void* data);
void opx_clock_cancel(OPXClock* clock, int id);

// ── Real time ─────────────────────────────────────────────────────────────────
// For what goes on while the game is closed: keep opx_real_time() in the save.

double opx_real_time(void);   // seconds since 1970
// Seconds since then, at most `most`. 0 if the computer's clock was turned back.
double opx_real_away(double savedAt, double most);

// Something that takes an hour or a day, whether the game is open or not. They are kept in the save by name:
//   opx_wait_start(save, "sword", 3600);
//   opx_ui_text("%.0f minutes", opx_wait_left(save, "sword") / 60);
//   if (opx_wait_done(save, "sword")) give(sword);       // true once
struct OPXSave;
void   opx_wait_start(struct OPXSave* save, const char* name, double seconds);
double opx_wait_left(const struct OPXSave* save, const char* name);    // seconds; 0 if it is over or was never started
bool   opx_wait_done(struct OPXSave* save, const char* name);          // it was started and is over; then it is gone

#endif // OPXIUM_CLOCK_H
