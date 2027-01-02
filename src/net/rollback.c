#include "opxium/net.h"
#include <stdlib.h>
#include <string.h>

#define MOST_INPUT 32
#define KEPT       128          // frames of input remembered
#define BACK       OPX_ROLLBACK_FRAMES
#define STATES     (BACK + 2)
#define TAG        0xB7         // the first byte of its messages

struct OPXRollback {
    OPXRollbackGame game;
    int      frame;                                 // the next to run
    uint8_t* states;                                // [f % STATES]: before frame f
    int      stateOf[STATES];
    uint8_t  inputs[OPX_ROLLBACK_PLAYERS][KEPT][MOST_INPUT];   // [f % KEPT]
    uint8_t  used[OPX_ROLLBACK_PLAYERS][KEPT][MOST_INPUT];     // what the frame was run with
    int      known[OPX_ROLLBACK_PLAYERS];           // input of every frame below this is known
    bool     have[OPX_ROLLBACK_PLAYERS][KEPT];      // also of some after it
    int      wrong;                                 // the first frame run with a wrong guess; -1 none
};

OPXRollback* opx_rollback_make(const OPXRollbackGame* game) {
    if (game->players < 1 || game->players > OPX_ROLLBACK_PLAYERS || game->me < 0 || game->me >= game->players ||
        game->inputSize == 0 || game->inputSize > MOST_INPUT || game->delay < 0 || game->delay > BACK || !game->step) return NULL;
    OPXRollback* rb = calloc(1, sizeof(OPXRollback));
    if (!rb) return NULL;
    rb->game   = *game;
    rb->states = malloc(game->size * STATES);
    if (!rb->states) { free(rb); return NULL; }
    for (int i = 0; i < STATES; i++) rb->stateOf[i] = -1;
    rb->wrong = -1;
    // Nobody can have pressed anything before the delay is over, so those frames are known: all zero
    for (int p = 0; p < game->players; p++) rb->known[p] = game->delay;
    return rb;
}

void opx_rollback_free(OPXRollback* rb) {
    if (!rb) return;
    free(rb->states);
    free(rb);
}

int opx_rollback_now(const OPXRollback* rb) { return rb->frame; }

int opx_rollback_sure(const OPXRollback* rb) {
    int sure = rb->known[0];
    for (int p = 1; p < rb->game.players; p++) if (rb->known[p] < sure) sure = rb->known[p];
    return sure;
}

void opx_rollback_input(OPXRollback* rb, int player, int frame, const void* input) {
    if (player < 0 || player >= rb->game.players || frame < rb->known[player] || frame >= rb->known[player] + KEPT / 2) return;
    uint8_t* at = rb->inputs[player][frame % KEPT];
    if (rb->have[player][frame % KEPT]) return;
    memcpy(at, input, rb->game.inputSize);
    rb->have[player][frame % KEPT] = true;
    while (rb->have[player][rb->known[player] % KEPT]) {
        const int f = rb->known[player]++;
        rb->have[player][f % KEPT] = false;
        // Run already, with a guess: was it right?
        if (f < rb->frame && memcmp(rb->used[player][f % KEPT], rb->inputs[player][f % KEPT], rb->game.inputSize) != 0 &&
            (rb->wrong < 0 || f < rb->wrong)) rb->wrong = f;
    }
}

static void run(OPXRollback* rb, int frame, bool again) {
    const size_t size = rb->game.inputSize;
    uint8_t all[OPX_ROLLBACK_PLAYERS * MOST_INPUT];
    memcpy(rb->states + rb->game.size * (size_t)(frame % STATES), rb->game.state, rb->game.size);
    rb->stateOf[frame % STATES] = frame;
    for (int p = 0; p < rb->game.players; p++) {
        // Not known yet: the same as the last that is
        const int from = frame < rb->known[p] ? frame : rb->known[p] - 1;
        uint8_t* used = rb->used[p][frame % KEPT];
        if (from >= 0) memcpy(used, rb->inputs[p][from % KEPT], size);
        else memset(used, 0, size);
        memcpy(all + size * (size_t)p, used, size);
    }
    rb->game.step(rb->game.state, all, again, rb->game.data);
}

static void go_back(OPXRollback* rb) {
    if (rb->wrong < 0) return;
    const int from = rb->wrong;
    rb->wrong = -1;
    if (rb->stateOf[from % STATES] != from) return;   // cannot be: frame() does not run that far ahead
    memcpy(rb->game.state, rb->states + rb->game.size * (size_t)(from % STATES), rb->game.size);
    for (int f = from; f < rb->frame; f++) run(rb, f, true);
}

bool opx_rollback_frame(OPXRollback* rb, const void* input) {
    go_back(rb);
    if (rb->frame - opx_rollback_sure(rb) >= BACK) return false;   // too far ahead of someone to be able to go back
    opx_rollback_input(rb, rb->game.me, rb->frame + rb->game.delay, input);
    run(rb, rb->frame, false);
    rb->frame++;
    return true;
}

uint32_t opx_rollback_hash(const OPXRollback* rb, int frame) {
    if (frame < 0 || frame > opx_rollback_sure(rb) || rb->stateOf[frame % STATES] != frame || (rb->wrong >= 0 && frame > rb->wrong)) return 0;
    const uint8_t* s = rb->states + rb->game.size * (size_t)(frame % STATES);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < rb->game.size; i++) h = (h ^ s[i]) * 16777619u;
    return h ? h : 1;
}

// ── Over the network ──────────────────────────────────────────────────────────
// TAG, player, count, frame of the first (4), then count inputs. Each message repeats the last ones,
// so one that is lost costs nothing.

static void send_player(OPXRollback* rb, OPXNet* net, int player, int to) {
    const size_t size = rb->game.inputSize;
    uint8_t m[7 + (BACK * 2 + 2) * MOST_INPUT];
    const int until = rb->known[player];
    int from = until - (BACK * 2 + 2);
    if (from < 0) from = 0;
    m[0] = TAG;
    m[1] = (uint8_t)player;
    m[2] = (uint8_t)(until - from);
    for (int i = 0; i < 4; i++) m[3 + i] = (uint8_t)((uint32_t)from >> (i * 8));
    for (int f = from; f < until; f++) memcpy(m + 7 + size * (size_t)(f - from), rb->inputs[player][f % KEPT], size);
    opx_net_send(net, to, m, 7 + size * (size_t)(until - from), false);
}

void opx_rollback_send(OPXRollback* rb, OPXNet* net) {
    if (!opx_net_is_host(net)) { send_player(rb, net, rb->game.me, 0); return; }
    for (int p = 0; p < rb->game.players; p++) send_player(rb, net, p, OPX_NET_ALL);
}

bool opx_rollback_event(OPXRollback* rb, const OPXNetEvent* e) {
    if (e->kind != OPX_NET_DATA || e->size < 7 || e->data[0] != TAG) return false;
    const int player = e->data[1], count = e->data[2];
    const size_t size = rb->game.inputSize;
    uint32_t first = 0;
    for (int i = 0; i < 4; i++) first |= (uint32_t)e->data[3 + i] << (i * 8);
    if (player == rb->game.me || first > 0x3FFFFFFF || e->size != 7 + size * (size_t)count) return true;
    for (int i = 0; i < count; i++) opx_rollback_input(rb, player, (int)first + i, e->data + 7 + size * (size_t)i);
    return true;
}
