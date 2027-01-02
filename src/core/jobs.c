#include "opxium/jobs.h"
#include "platform.h"
#include <stdlib.h>
#include <string.h>

#define MOST_THREADS 32

struct OPXJob {
    OPXJob*   next;
    void    (*fn)(void* data);
    void*     data;
    OPXJobsFn each;              // for opx_jobs_for: pieces of it are handed out
    int       count, batch;
    int       given, finished;   // how many of `count`
    bool      waiting;           // still in the list
    bool      done;
};

static struct {
    OPXPlatformLock*   lock;     // for all of this, and for the jobs themselves
    OPXPlatformThread* threads[MOST_THREADS];
    uintptr_t          ids[MOST_THREADS];
    int                count;
    bool               started, stop;
    OPXJob*            first;
} J;

static void take_out(OPXJob* job) {
    for (OPXJob** at = &J.first; *at; at = &(*at)->next)
        if (*at == job) { *at = job->next; break; }
    job->waiting = false;
}

// Does one piece of a job. The lock is held before and after, not while working.
static void work_on(OPXJob* job) {
    const int from = job->given;
    const int to   = job->each ? (job->count - from < job->batch ? job->count : from + job->batch) : job->count;
    job->given = to;
    if (to == job->count) take_out(job);
    opx_platform_unlock(J.lock);
    if (job->each) job->each(from, to, job->data);
    else job->fn(job->data);
    opx_platform_lock(J.lock);
    job->finished += to - from;
    if (job->finished == job->count) {
        job->done = true;
        opx_platform_wake(J.lock);
    }
}

static void worker(void* data) {
    opx_platform_lock(J.lock);
    J.ids[(int)(intptr_t)data] = opx_platform_thread_id();
    while (!J.stop) {
        if (J.first) work_on(J.first);
        else opx_platform_wait(J.lock);
    }
    opx_platform_unlock(J.lock);
}

// The game's thread is the only one that starts and stops them
static bool start(void) {
    if (J.started) return J.count > 0;
    J.started = true;
    J.lock = opx_platform_lock_make();
    int want = opx_platform_cores() - 1;
    if (want > MOST_THREADS) want = MOST_THREADS;
    if (!J.lock) return false;
    opx_platform_lock(J.lock);   // so that none begins before its number is known
    for (int i = 0; i < want; i++) {
        J.threads[J.count] = opx_platform_thread_start(worker, (void*)(intptr_t)J.count);
        if (!J.threads[J.count]) break;
        J.count++;
    }
    opx_platform_unlock(J.lock);
    return J.count > 0;
}

static bool on_worker(void) {   // the lock is held
    const uintptr_t me = opx_platform_thread_id();
    for (int i = 0; i < J.count; i++) if (J.ids[i] == me) return true;
    return false;
}

static void put_in(OPXJob* job) {
    OPXJob** end = &J.first;
    while (*end) end = &(*end)->next;
    *end = job;
    job->next = NULL;
    job->waiting = true;
    opx_platform_wake(J.lock);
}

void opx_jobs_for(int count, int batch, OPXJobsFn fn, void* data) {
    if (count <= 0) return;
    if (batch <= 0) batch = count / (opx_jobs_threads() * 4) + 1;
    if (count <= batch || !J.lock || J.count == 0) { fn(0, count, data); return; }
    OPXJob job = {.each = fn, .data = data, .count = count, .batch = batch};
    opx_platform_lock(J.lock);
    if (on_worker()) {
        opx_platform_unlock(J.lock);
        fn(0, count, data);
        return;
    }
    put_in(&job);
    while (job.waiting) work_on(&job);   // this thread helps, with this job only
    while (!job.done) opx_platform_wait(J.lock);
    opx_platform_unlock(J.lock);
}

OPXJob* opx_job_start(void (*fn)(void* data), void* data) {
    OPXJob* job = calloc(1, sizeof(OPXJob));
    if (!job) return NULL;
    job->fn    = fn;
    job->data  = data;
    job->count = 1;
    if (!start()) {   // one core: done now
        fn(data);
        job->done = true;
        return job;
    }
    opx_platform_lock(J.lock);
    put_in(job);
    opx_platform_unlock(J.lock);
    return job;
}

bool opx_job_done(const OPXJob* job) {
    if (!job) return true;
    if (!J.lock) return job->done;
    opx_platform_lock(J.lock);
    const bool done = job->done;
    opx_platform_unlock(J.lock);
    return done;
}

void opx_job_wait(OPXJob* job) {
    if (!job) return;
    if (J.lock) {
        opx_platform_lock(J.lock);
        if (job->waiting) work_on(job);   // nobody has begun: do it here
        while (!job->done) opx_platform_wait(J.lock);
        opx_platform_unlock(J.lock);
    }
    free(job);
}

int opx_jobs_threads(void) {
    start();
    return J.count + 1;
}

void opx_jobs_stop(void) {
    if (!J.started) return;
    if (J.lock) {
        opx_platform_lock(J.lock);
        while (J.first) work_on(J.first);   // what was asked for is done
        J.stop = true;
        opx_platform_wake(J.lock);
        opx_platform_unlock(J.lock);
        for (int i = 0; i < J.count; i++) opx_platform_thread_join(J.threads[i]);
        opx_platform_lock_free(J.lock);
    }
    memset(&J, 0, sizeof(J));
}
