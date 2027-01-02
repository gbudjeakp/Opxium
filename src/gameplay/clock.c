#include "opxium/clock.h"
#include "opxium/save.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define A_MOMENT 1e-7   // days: hides that 1/24 is not a whole number in binary

struct OPXClockDue_ {
    int        id;
    double     when;
    double     every;   // 0: once
    double     round;   // how many times `every` the next one is; counted, so nothing adds up
    OPXClockFn fn;
    void*      data;
};

OPXClock opx_clock_make(int hoursPerDay, int daysPerMonth, int monthsPerYear) {
    OPXClock c = {0};
    c.daysPerSecond  = 1.0 / 1440.0;
    c.minutesPerHour = 60;
    c.hoursPerDay    = hoursPerDay > 0 ? hoursPerDay : 24;
    c.daysPerMonth   = daysPerMonth > 0 ? daysPerMonth : 30;
    c.monthsPerYear  = monthsPerYear > 0 ? monthsPerYear : 12;
    return c;
}

void opx_clock_free(OPXClock* c) {
    free(c->due);
    c->due = NULL;
    c->dueCount = c->dueCapacity = 0;
}

static int add(OPXClock* c, struct OPXClockDue_ d) {
    if (c->dueCount == c->dueCapacity) {
        const int bigger = c->dueCapacity ? c->dueCapacity * 2 : 8;
        struct OPXClockDue_* grown = realloc(c->due, sizeof(*grown) * (size_t)bigger);
        if (!grown) return 0;
        c->due = grown;
        c->dueCapacity = bigger;
    }
    d.id = ++c->nextId;
    c->due[c->dueCount++] = d;
    return d.id;
}

int opx_clock_at(OPXClock* c, double when, OPXClockFn fn, void* data) {
    if (!fn || !(when > c->time)) return 0;
    return add(c, (struct OPXClockDue_){.when = when, .fn = fn, .data = data});
}

int opx_clock_every(OPXClock* c, double days, OPXClockFn fn, void* data) {
    if (!fn || !(days > A_MOMENT)) return 0;
    const double round = floor(c->time / days + A_MOMENT) + 1.0;
    return add(c, (struct OPXClockDue_){.when = round * days, .every = days, .round = round, .fn = fn, .data = data});
}

void opx_clock_cancel(OPXClock* c, int id) {
    for (int i = 0; i < c->dueCount; i++)
        if (c->due[i].id == id) {   // the order is kept: of two due together, the one asked for first goes first
            memmove(&c->due[i], &c->due[i + 1], sizeof(c->due[0]) * (size_t)(c->dueCount - i - 1));
            c->dueCount--;
            return;
        }
}

void opx_clock_skip(OPXClock* c, double days) {
    if (!(days > 0.0) || !isfinite(days)) return;
    const double until = c->time + days;
    for (;;) {
        int next = -1;
        for (int i = 0; i < c->dueCount; i++)
            if (c->due[i].when <= until && (next < 0 || c->due[i].when < c->due[next].when)) next = i;
        if (next < 0) break;
        // What is called may add and cancel others, so this one is settled before it runs
        const struct OPXClockDue_ d = c->due[next];
        if (d.every > 0.0) {
            c->due[next].round += 1.0;
            c->due[next].when = c->due[next].round * d.every;
        } else {
            opx_clock_cancel(c, d.id);
        }
        if (d.when > c->time) c->time = d.when;
        d.fn(c, d.when, d.data);
    }
    if (until > c->time) c->time = until;
}

void opx_clock_update(OPXClock* c, float dt) {
    if (!c->paused) opx_clock_skip(c, (double)dt * c->daysPerSecond);
}

OPXDate opx_clock_date(const OPXClock* c) {
    OPXDate d;
    const double time = (c->time > 0.0 ? c->time : 0.0) + A_MOMENT;
    const double whole = floor(time);
    const long long day = (long long)whole;
    const long long months = day / c->daysPerMonth;
    d.day   = (int)(day % c->daysPerMonth) + 1;
    d.month = (int)(months % c->monthsPerYear) + 1;
    d.year  = (int)(months / c->monthsPerYear) + 1;
    const int minutes = (int)((time - whole) * c->hoursPerDay * c->minutesPerHour);
    d.hour   = minutes / c->minutesPerHour;
    d.minute = minutes % c->minutesPerHour;
    d.season = -1;
    if (c->seasons && c->seasonCount > 0) {
        const long long yearDays = (long long)c->daysPerMonth * c->monthsPerYear;
        d.season = (int)(day % yearDays * c->seasonCount / yearDays);
    }
    return d;
}

double opx_clock_when(const OPXClock* c, int year, int month, int day, int hour) {
    return ((year - 1.0) * c->monthsPerYear + (month - 1)) * c->daysPerMonth + (day - 1) + (double)hour / c->hoursPerDay;
}

const char* opx_clock_season(const OPXClock* c) {
    const int s = opx_clock_date(c).season;
    return s >= 0 && c->seasons[s] ? c->seasons[s] : "";
}

double opx_real_time(void) { return (double)time(NULL); }

double opx_real_away(double savedAt, double most) {
    const double away = opx_real_time() - savedAt;
    return away > 0.0 ? fmin(away, most) : 0.0;   // also for a save without the time
}

// Each is a group in the save: when it began and how long it takes
void opx_wait_start(OPXSave* save, const char* name, double seconds) {
    OPXSave* timers = opx_save_group(save, "timers");
    OPXSave* one = timers ? opx_save_group(timers, name) : NULL;
    if (!one) return;
    opx_save_set_number(one, "from", opx_real_time());
    opx_save_set_number(one, "takes", fmax(seconds, 0));
}

static const OPXSave* timer_of(const OPXSave* save, const char* name) {
    return opx_save_get_group(opx_save_get_group(save, "timers"), name);
}

double opx_wait_left(const OPXSave* save, const char* name) {
    const OPXSave* one = timer_of(save, name);
    const double takes = opx_save_number(one, "takes", 0);
    return takes - opx_real_away(opx_save_number(one, "from", 0), takes);
}

bool opx_wait_done(OPXSave* save, const char* name) {
    if (!timer_of(save, name) || opx_wait_left(save, name) > 0) return false;
    opx_save_remove(opx_save_group(save, "timers"), name);
    return true;
}
