// Unit tests for the network (on this computer, with packets lost on purpose) and for rollback
#include "opxium/net.h"
#include <stdio.h>
#include <string.h>
#include "../src/core/platform.h"

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
            failures++;                                                          \
        }                                                                        \
    } while (0)

static void both(OPXNet* a, OPXNet* b) { opx_net_update(a); opx_net_update(b); }

static bool connect_two(OPXNet* host, OPXNet* guest) {
    const double until = opx_platform_time() + 6;
    bool h = false, g = false;
    OPXNetEvent e;
    while (opx_platform_time() < until && !(h && g)) {
        both(host, guest);
        while (opx_net_next(host, &e)) h = h || e.kind == OPX_NET_JOINED;
        while (opx_net_next(guest, &e)) g = g || e.kind == OPX_NET_JOINED;
    }
    return h && g;
}

static void test_messages(void) {
    opx_net_version(7);
    OPXNet* host = opx_net_host(0, 1);
    OPXNet* guest = host ? opx_net_join("127.0.0.1", opx_net_port(host)) : NULL;
    CHECK(host && guest);
    if (!host || !guest) return;
    opx_net_simulate(host, 0.3f, 0.005f);
    opx_net_simulate(guest, 0.3f, 0.005f);
    CHECK(connect_two(host, guest));
    CHECK(opx_net_peers(host) == 1 && opx_net_connected(guest, 0) && !opx_net_connected(host, 1));
    CHECK(!opx_net_send(host, 3, "x", 1, true) && !opx_net_send(host, 0, "x", OPX_NET_MAX_SIZE + 1, true));

    enum { N = 400 };
    for (int i = 0; i < N; i++) {
        CHECK(opx_net_send(guest, 0, &i, sizeof(i), true));
        opx_net_send(guest, 0, "maybe", 5, false);
    }
    int next = 0, maybe = 0;
    bool order = true;
    const double until = opx_platform_time() + 20;
    OPXNetEvent e;
    while (next < N && opx_platform_time() < until) {
        both(host, guest);
        while (opx_net_next(host, &e)) {
            int got = -1;
            if (e.size == 5) { maybe++; continue; }
            memcpy(&got, e.data, e.size == sizeof(got) ? sizeof(got) : 0);
            order = order && got == next++;
        }
    }
    CHECK(next == N && order);                       // all of them, in order
    CHECK(maybe > 100 && maybe < N);                 // and these were lost now and then

    // A second one finds no room, and one with another version is not let in
    OPXNet* third = opx_net_join("127.0.0.1", opx_net_port(host));
    for (const double t = opx_platform_time() + 0.3; opx_platform_time() < t;) { both(host, guest); opx_net_update(third); }
    CHECK(!opx_net_connected(third, 0));
    opx_net_close(third);

    opx_net_close(guest);
    bool left = false;
    for (const double t = opx_platform_time() + 1; opx_platform_time() < t && !left;) {
        opx_net_update(host);
        while (opx_net_next(host, &e)) left = left || e.kind == OPX_NET_LEFT;
    }
    CHECK(left && opx_net_peers(host) == 0);
    opx_net_version(8);
    guest = opx_net_join("127.0.0.1", opx_net_port(host));
    opx_net_version(7);
    for (const double t = opx_platform_time() + 0.3; opx_platform_time() < t;) both(host, guest);
    CHECK(opx_net_peers(host) == 0);
    opx_net_close(guest);
    opx_net_close(host);
    CHECK(opx_net_join("no such computer.invalid", 1) == NULL);
}

// ── Rollback ──────────────────────────────────────────────────────────────────

typedef struct { int x[2]; unsigned mix; int frames; } World;

static void step(void* state, const void* inputs, bool again, void* data) {
    World* w = state;
    const signed char* in = inputs;
    if (again) ++*(int*)data;
    for (int p = 0; p < 2; p++) {
        w->x[p] += in[p];
        w->mix = w->mix * 31u + (unsigned)(in[p] + 5) * (unsigned)(p + 1);
    }
    w->frames++;
}

static signed char pressed(int player, int frame) { return (signed char)((frame / (player ? 7 : 11)) % 3 - 1); }

static void test_rollback(void) {
    World w[2] = {0}, truth = {0};
    int redone[2] = {0}, unused = 0;
    OPXRollback* rb[2];
    for (int p = 0; p < 2; p++) {
        rb[p] = opx_rollback_make(&(OPXRollbackGame){.state = &w[p], .size = sizeof(World), .inputSize = 1, .players = 2, .me = p,
                                                     .delay = 1, .step = step, .data = &redone[p]});
        CHECK(rb[p] != NULL);
    }
    // Nothing from the other: it goes on only as far as it can go back
    for (int i = 0; i < 40; i++) { const signed char in = pressed(0, i); opx_rollback_frame(rb[0], &in); }
    CHECK(opx_rollback_now(rb[0]) == OPX_ROLLBACK_FRAMES + 1 && opx_rollback_sure(rb[0]) == 1);
    opx_rollback_free(rb[0]);
    memset(&w[0], 0, sizeof(World));
    rb[0] = opx_rollback_make(&(OPXRollbackGame){.state = &w[0], .size = sizeof(World), .inputSize = 1, .players = 2, .me = 0,
                                                 .delay = 1, .step = step, .data = &redone[0]});

    OPXNet* net[2];
    net[0] = opx_net_host(0, 1);
    net[1] = opx_net_join("127.0.0.1", opx_net_port(net[0]));
    CHECK(net[1] && connect_two(net[0], net[1]));
    for (int p = 0; p < 2; p++) opx_net_simulate(net[p], 0.2f, 0.004f);
    enum { FRAMES = 600 };
    int asked[2] = {0};
    const double until = opx_platform_time() + 20;
    while ((opx_rollback_sure(rb[0]) < FRAMES || opx_rollback_sure(rb[1]) < FRAMES) && opx_platform_time() < until) {
        const double tick = opx_platform_time() + 0.001;
        for (int p = 0; p < 2; p++) {
            OPXNetEvent e;
            opx_net_update(net[p]);
            while (opx_net_next(net[p], &e)) opx_rollback_event(rb[p], &e);
            const signed char in = pressed(p, asked[p]);
            if (opx_rollback_frame(rb[p], &in)) asked[p]++;
            opx_rollback_send(rb[p], net[p]);
        }
        while (opx_platform_time() < tick) {}
    }
    CHECK(opx_rollback_sure(rb[0]) >= FRAMES && opx_rollback_sure(rb[1]) >= FRAMES);
    CHECK(redone[0] > 0 && redone[1] > 0);               // they did guess wrong
    // Both at a frame that both are sure of: the same, and the same as a game without a network
    int common = opx_rollback_sure(rb[0]) < opx_rollback_sure(rb[1]) ? opx_rollback_sure(rb[0]) : opx_rollback_sure(rb[1]);
    const signed char still = 0;
    opx_rollback_frame(rb[0], &still);                   // does what it had to do over
    opx_rollback_frame(rb[1], &still);
    bool compared = false;
    for (int f = common; f > common - OPX_ROLLBACK_FRAMES && !compared; f--) {
        const uint32_t a = opx_rollback_hash(rb[0], f), b = opx_rollback_hash(rb[1], f);
        if (!a || !b) continue;
        CHECK(a == b);
        for (int i = 0; i < f; i++) {
            const signed char in[2] = {i < 1 ? 0 : pressed(0, i - 1), i < 1 ? 0 : pressed(1, i - 1)};
            step(&truth, in, false, &unused);
        }
        unsigned h = 2166136261u;
        for (size_t i = 0; i < sizeof(truth); i++) h = (h ^ ((const unsigned char*)&truth)[i]) * 16777619u;
        CHECK(h == a);
        compared = true;
    }
    CHECK(compared);
    for (int p = 0; p < 2; p++) { opx_rollback_free(rb[p]); opx_net_close(net[p]); }
}

int main(void) {
    test_messages();
    test_rollback();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    printf("Network and rollback tests passed\n");
    return 0;
}
