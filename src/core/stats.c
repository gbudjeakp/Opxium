#include "opxium/stats.h"
#include "opxium/save.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// An effect with its own copies of the names
struct OPXRunningEffect_ {
    OPXEffect e;
    char      source[48], stat[32];
    double    left;       // seconds
    double    nextTick;   // seconds until
    bool      ended;      // goes at the end of the update
};

static void copy_name(char* out, size_t capacity, const char* name) {
    snprintf(out, capacity, "%s", name ? name : "");
}

static OPXStat* find(const OPXStats* s, const char* name) {
    if (!s || !name) return NULL;
    for (int i = 0; i < s->count; i++)
        if (strcmp(s->stats[i].name, name) == 0) return &s->stats[i];
    return NULL;
}

static OPXStat* find_or_make(OPXStats* s, const char* name) {
    OPXStat* st = find(s, name);
    if (st || !name || !*name) return st;
    if (s->count == s->capacity) {
        int bigger = s->capacity ? s->capacity * 2 : 16;
        OPXStat* grown = realloc(s->stats, sizeof(OPXStat) * (size_t)bigger);
        if (!grown) return NULL;
        s->stats = grown;
        s->capacity = bigger;
    }
    st = &s->stats[s->count++];
    memset(st, 0, sizeof(*st));
    copy_name(st->name, sizeof(st->name), name);
    return st;
}

void opx_stats_free(OPXStats* s) {
    if (!s) return;
    free(s->stats);
    free(s->modifiers);
    free(s->effects);
    memset(s, 0, sizeof(*s));
}

// Every modifier of one stat, summed
static void sum_modifiers(const OPXStats* s, const char* name, double* add, double* pct) {
    *add = *pct = 0;
    for (int i = 0; i < s->modifierCount; i++)
        if (strcmp(s->modifiers[i].stat, name) == 0) {
            *add += s->modifiers[i].add;
            *pct += s->modifiers[i].percent;
        }
    for (int i = 0; i < s->effectCount; i++) {
        const struct OPXRunningEffect_* r = &s->effects[i];
        if (r->ended || strcmp(r->stat, name) != 0) continue;
        const double part = r->e.fades && r->e.seconds > 0 ? r->left / r->e.seconds : 1.0;
        *add += r->e.add * part;
        *pct += r->e.percent * part;
    }
}

static double value_of(const OPXStats* s, const OPXStat* st, int depth) {
    double add, pct;
    sum_modifiers(s, st->name, &add, &pct);
    double v = (st->base + add) * (1.0 + pct / 100.0);
    if (!st->limited) return v;
    double top = st->max;
    if (st->maxStat[0]) {
        const OPXStat* other = find(s, st->maxStat);
        top = other && other != st && depth < 4 ? value_of(s, other, depth + 1) : INFINITY;
    }
    if (v > top) v = top;
    if (v < st->min) v = st->min;
    return v;
}

void opx_stat_set(OPXStats* s, const char* name, double base) {
    OPXStat* st = find_or_make(s, name);
    if (st) st->base = base;
}

double opx_stat_base(const OPXStats* s, const char* name) {
    const OPXStat* st = find(s, name);
    return st ? st->base : 0.0;
}

double opx_stat(const OPXStats* s, const char* name) {
    const OPXStat* st = find(s, name);
    return st ? value_of(s, st, 0) : 0.0;
}

bool opx_stat_has(const OPXStats* s, const char* name) { return find(s, name) != NULL; }

double opx_stat_change(OPXStats* s, const char* name, double amount) {
    OPXStat* st = find_or_make(s, name);
    if (!st) return 0.0;
    st->base += amount;
    // The base itself is kept inside the limits, so healing past the top is not banked
    if (st->limited) {
        double add, pct;
        sum_modifiers(s, name, &add, &pct);
        double scale = 1.0 + pct / 100.0, kept = value_of(s, st, 0);
        if (scale != 0.0 && (st->base + add) * scale != kept) st->base = kept / scale - add;
    }
    return value_of(s, st, 0);
}

void opx_stat_limit(OPXStats* s, const char* name, double min, double max) {
    OPXStat* st = find_or_make(s, name);
    if (!st) return;
    st->limited = true;
    st->min = min;
    st->max = max;
    st->maxStat[0] = '\0';
}

void opx_stat_limit_by(OPXStats* s, const char* name, double min, const char* maxStat) {
    OPXStat* st = find_or_make(s, name);
    if (!st) return;
    st->limited = true;
    st->min = min;
    st->max = INFINITY;
    copy_name(st->maxStat, sizeof(st->maxStat), maxStat);
}

void opx_stat_modify(OPXStats* s, const char* stat, const char* source, double add, double percent) {
    if (!s || !stat) return;
    find_or_make(s, stat);
    if (s->modifierCount == s->modifierCapacity) {
        int bigger = s->modifierCapacity ? s->modifierCapacity * 2 : 16;
        OPXStatModifier* grown = realloc(s->modifiers, sizeof(OPXStatModifier) * (size_t)bigger);
        if (!grown) return;
        s->modifiers = grown;
        s->modifierCapacity = bigger;
    }
    OPXStatModifier* m = &s->modifiers[s->modifierCount++];
    copy_name(m->stat, sizeof(m->stat), stat);
    copy_name(m->source, sizeof(m->source), source);
    m->add = add;
    m->percent = percent;
}

int opx_stat_unmodify(OPXStats* s, const char* source) {
    if (!s || !source) return 0;
    int kept = 0, removed = 0;
    for (int i = 0; i < s->modifierCount; i++) {
        if (strcmp(s->modifiers[i].source, source) == 0) { removed++; continue; }
        s->modifiers[kept++] = s->modifiers[i];
    }
    s->modifierCount = kept;
    return removed;
}

bool opx_stat_modified_by(const OPXStats* s, const char* source) {
    if (!s || !source) return false;
    for (int i = 0; i < s->modifierCount; i++)
        if (strcmp(s->modifiers[i].source, source) == 0) return true;
    return false;
}

void opx_stats_settle(OPXStats* s) {
    for (int i = 0; i < s->count; i++)
        if (s->stats[i].limited) opx_stat_change(s, s->stats[i].name, 0.0);
}

// ── Effects that run out ──────────────────────────────────────────────────────

static void sweep_effects(OPXStats* s) {
    int kept = 0;
    for (int i = 0; i < s->effectCount; i++)
        if (!s->effects[i].ended) s->effects[kept++] = s->effects[i];
    s->effectCount = kept;
}

// What a callback is given: names that stay good if the list moves
static OPXEffect shown(struct OPXRunningEffect_* copy) {
    OPXEffect e = copy->e;
    e.source = copy->source;
    e.stat   = copy->stat[0] ? copy->stat : NULL;
    return e;
}

static struct OPXRunningEffect_* new_effect(OPXStats* s) {
    if (s->effectCount == s->effectCapacity) {
        int bigger = s->effectCapacity ? s->effectCapacity * 2 : 8;
        struct OPXRunningEffect_* grown = realloc(s->effects, sizeof(*grown) * (size_t)bigger);
        if (!grown) return NULL;
        s->effects = grown;
        s->effectCapacity = bigger;
    }
    struct OPXRunningEffect_* r = &s->effects[s->effectCount++];
    memset(r, 0, sizeof(*r));
    return r;
}

static void begin_effect(struct OPXRunningEffect_* r, const OPXEffect* e) {
    r->e = *e;
    copy_name(r->source, sizeof(r->source), e->source);
    copy_name(r->stat, sizeof(r->stat), e->stat);
    r->e.source = r->e.stat = NULL;   // the copies are used; these would point into the game
    r->left = e->seconds;
    r->nextTick = e->tick;
}

void opx_effect_add(OPXStats* s, const OPXEffect* e) {
    if (!s || !e || !e->source) return;
    if (e->stat) find_or_make(s, e->stat);
    char source[sizeof(((struct OPXRunningEffect_*)0)->source)], stat[sizeof(((struct OPXRunningEffect_*)0)->stat)];
    copy_name(source, sizeof(source), e->source);   // cut short the same way
    copy_name(stat, sizeof(stat), e->stat);
    struct OPXRunningEffect_* same = NULL;   // of several, the one that ends first
    int count = 0;
    for (int i = 0; i < s->effectCount; i++) {
        struct OPXRunningEffect_* r = &s->effects[i];
        if (r->ended || strcmp(r->source, source) != 0 || strcmp(r->stat, stat) != 0) continue;
        count++;
        if (!same || r->left < same->left) same = r;
    }
    const bool another = !same || (e->stacking == OPX_STACK_ADD && (e->most <= 0 || count < e->most));
    if (another) {
        struct OPXRunningEffect_* r = new_effect(s);
        if (!r) return;
        begin_effect(r, e);
    } else if (e->stacking == OPX_STACK_KEEP) {
        return;
    } else {
        const double left = same->left, tick = same->nextTick;
        begin_effect(same, e);
        if (e->stacking == OPX_STACK_EXTEND && e->seconds > 0) same->left = same->e.seconds = left + e->seconds;
        if (e->tick > 0 && tick > 0 && tick < e->tick) same->nextTick = tick;   // poisoning again does not put off the next tick
    }
    opx_stats_settle(s);
}

void opx_effects_update(OPXStats* s, int clock, double dt) {
    if (!s || !(dt > 0) || s->updatingEffects) return;
    s->updatingEffects = true;   // the list may grow now, but nothing leaves its place
    const int count = s->effectCount;   // those added meanwhile begin with the next update
    bool changed = false;
    for (int i = 0; i < count; i++) {
        if (s->effects[i].ended || s->effects[i].e.clock != clock) continue;
        const bool endless = !(s->effects[i].e.seconds > 0);
        double time = endless ? dt : fmin(dt, s->effects[i].left);
        while (!s->effects[i].ended && s->effects[i].e.tick > 0 && s->effects[i].nextTick <= time + 1e-9) {
            struct OPXRunningEffect_* r = &s->effects[i];
            time -= r->nextTick;
            if (!endless) r->left -= r->nextTick;
            r->nextTick = r->e.tick;
            struct OPXRunningEffect_ copy = *r;
            const OPXEffect e = shown(&copy);
            if (e.onTick) e.onTick(s, &e, e.user);
        }
        struct OPXRunningEffect_* r = &s->effects[i];
        if (r->ended) continue;
        r->nextTick -= time;
        if (endless) continue;
        r->left -= time;
        changed = changed || r->e.fades;
        if (r->left > 1e-9) continue;
        r->ended = changed = true;
        struct OPXRunningEffect_ copy = *r;
        const OPXEffect e = shown(&copy);
        if (e.onEnd) e.onEnd(s, &e, e.user);
    }
    s->updatingEffects = false;
    sweep_effects(s);
    if (changed) opx_stats_settle(s);
}

double opx_effect_left(const OPXStats* s, const char* source) {
    double most = 0;
    for (int i = 0; source && i < s->effectCount; i++) {
        const struct OPXRunningEffect_* r = &s->effects[i];
        if (r->ended || strcmp(r->source, source) != 0) continue;
        most = fmax(most, r->e.seconds > 0 ? r->left : INFINITY);
    }
    return most;
}

int opx_effect_count(const OPXStats* s, const char* source) {
    int count = 0;
    for (int i = 0; i < s->effectCount; i++)
        if (!s->effects[i].ended && (!source || strcmp(s->effects[i].source, source) == 0)) count++;
    return count;
}

int opx_effect_end(OPXStats* s, const char* source) {
    if (!s || !source) return 0;
    char name[sizeof(s->effects->source)];
    copy_name(name, sizeof(name), source);   // it may point into the list
    const bool updating = s->updatingEffects;
    s->updatingEffects = true;
    const int count = s->effectCount;
    int ended = 0;
    for (int i = 0; i < count; i++) {
        struct OPXRunningEffect_* r = &s->effects[i];
        if (r->ended || strcmp(r->source, name) != 0) continue;
        r->ended = true;
        ended++;
        struct OPXRunningEffect_ copy = *r;
        const OPXEffect e = shown(&copy);
        if (e.onEnd) e.onEnd(s, &e, e.user);
    }
    s->updatingEffects = updating;
    if (!updating) sweep_effects(s);
    if (ended) opx_stats_settle(s);
    return ended;
}

enum { SAVED_NUMBERS = 10 };

void opx_effects_save(const OPXStats* s, OPXSave* save, const char* prefix) {
    if (!s || !save) return;
    char key[128];
    int count = 0;
    for (int i = 0; i < s->effectCount; i++) {
        const struct OPXRunningEffect_* r = &s->effects[i];
        if (r->ended) continue;
        const double numbers[SAVED_NUMBERS] = {r->e.add, r->e.percent, r->e.seconds, r->e.fades, r->e.stacking,
                                               r->e.most, r->e.tick, r->e.clock, r->left, r->nextTick};
        snprintf(key, sizeof(key), "%seffect%d.source", prefix ? prefix : "", count);
        opx_save_set_string(save, key, r->source);
        snprintf(key, sizeof(key), "%seffect%d.stat", prefix ? prefix : "", count);
        opx_save_set_string(save, key, r->stat);
        snprintf(key, sizeof(key), "%seffect%d.numbers", prefix ? prefix : "", count);
        opx_save_set_numbers(save, key, numbers, SAVED_NUMBERS);
        count++;
    }
    snprintf(key, sizeof(key), "%seffects", prefix ? prefix : "");
    opx_save_set_number(save, key, count);
}

void opx_effects_load(OPXStats* s, const OPXSave* save, const char* prefix, OPXEffectFind find_functions, void* data) {
    if (!s || !save || s->updatingEffects) return;
    char key[128];
    snprintf(key, sizeof(key), "%seffects", prefix ? prefix : "");
    const int count = (int)opx_save_number(save, key, 0);
    s->effectCount = 0;
    for (int i = 0; i < count; i++) {
        double n[SAVED_NUMBERS];
        snprintf(key, sizeof(key), "%seffect%d.numbers", prefix ? prefix : "", i);
        if (opx_save_numbers(save, key, n, SAVED_NUMBERS) != SAVED_NUMBERS) continue;
        OPXEffect e = {.add = n[0], .percent = n[1], .seconds = n[2], .fades = n[3] != 0, .stacking = (OPXStacking)(int)n[4],
                       .most = (int)n[5], .tick = n[6], .clock = (int)n[7]};
        snprintf(key, sizeof(key), "%seffect%d.source", prefix ? prefix : "", i);
        e.source = opx_save_string(save, key, "");
        snprintf(key, sizeof(key), "%seffect%d.stat", prefix ? prefix : "", i);
        e.stat = opx_save_string(save, key, "");
        if (!*e.source) continue;
        if (*e.stat) find_or_make(s, e.stat);
        if (find_functions) find_functions(&e, data);
        struct OPXRunningEffect_* r = new_effect(s);
        if (!r) return;
        begin_effect(r, &e);
        r->left = n[8];
        r->nextTick = n[9];
    }
}

int opx_stats_count(const OPXStats* s) { return s ? s->count : 0; }

const char* opx_stats_name(const OPXStats* s, int index) {
    return s && index >= 0 && index < s->count ? s->stats[index].name : NULL;
}

void opx_stats_save(const OPXStats* s, OPXSave* save, const char* prefix) {
    if (!s || !save) return;
    char key[128];
    for (int i = 0; i < s->count; i++) {
        snprintf(key, sizeof(key), "%s%s", prefix ? prefix : "", s->stats[i].name);
        opx_save_set_number(save, key, s->stats[i].base);
    }
}

void opx_stats_load(OPXStats* s, const OPXSave* save, const char* prefix) {
    if (!s || !save) return;
    char key[128];
    for (int i = 0; i < s->count; i++) {
        snprintf(key, sizeof(key), "%s%s", prefix ? prefix : "", s->stats[i].name);
        s->stats[i].base = opx_save_number(save, key, s->stats[i].base);
    }
}

// ── Experience and levels ─────────────────────────────────────────────────────

OPXXp    opx_xp_make(double firstLevelXp, double growth) {
    OPXXp l = {0};
    l.level  = 1;
    l.first  = firstLevelXp > 0 ? firstLevelXp : 100;
    l.growth = growth > 0 ? growth : 1.5;
    return l;
}

double opx_xp_needed(const OPXXp* l) {
    return l->first * pow(l->growth, l->level - 1);
}

int opx_xp_add(OPXXp* l, double xp) {
    int gained = 0;
    if (xp <= 0) return 0;
    l->xp += xp;
    while (l->xp >= opx_xp_needed(l)) {
        if (l->maxLevel > 0 && l->level >= l->maxLevel) {
            l->xp = opx_xp_needed(l);   // full at the top
            break;
        }
        l->xp -= opx_xp_needed(l);
        l->level++;
        gained++;
    }
    return gained;
}

double opx_xp_progress(const OPXXp* l) {
    double need = opx_xp_needed(l);
    return need > 0 ? fmin(l->xp / need, 1.0) : 0.0;
}

// ── Checks ────────────────────────────────────────────────────────────────────

float opx_check_chance(double skill, double difficulty) {
    double c = 0.5 + (skill - difficulty) * 0.05;
    if (c < 0.05) c = 0.05;
    if (c > 0.95) c = 0.95;
    return (float)c;
}

OPXCheck opx_check_odds(OPXRandom* rng, float chance) {
    OPXCheck c = {0};
    c.chance   = chance;
    c.roll     = opx_random_unit(rng ? rng : opx_rand_shared());
    c.success  = c.roll < chance;
    c.critical = c.roll < chance * 0.1f;
    return c;
}

OPXCheck opx_check(OPXRandom* rng, double skill, double difficulty) {
    return opx_check_odds(rng, opx_check_chance(skill, difficulty));
}
