#include "opxium/net.h"
#include "../core/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Every packet: the kind (1 byte), the number of the connection (8), then by kind
//   HELLO     version (4), and filler, so that an answer is never longer than what asked for it
//   WELCOME   the salt of the HELLO (8)
//   DATA      what was received so far (2), the sender's clock (4), the clock being answered (4), its
//             age (2), sure or not (1), its number (2), then the message
//   KEEP      the same without a message
//   BYE
// The connection number is half the joiner's and half the host's, both random: a stranger who cannot
// see the packets cannot speak for a player.

enum { HELLO = 0x51, WELCOME, DATA, KEEP, BYE };
#define HEAD       9
#define DATA_HEAD  (HEAD + 15)
#define HELLO_SIZE 64
#define WINDOW     64       // messages under way at once
#define QUEUE      1024     // messages waiting to arrive, at most
#define TIMEOUT    8.0
#define KEEP_EVERY 0.1
#define MAX_HELD   512

typedef struct { uint8_t* data; uint16_t size; double sent; bool under; } Message;

typedef struct {
    bool            used, open;
    OPXPlatformAddress address;
    uint32_t        salt, mine;      // the joiner's half and the host's
    double          heard, spoke, hello;
    // Messages that must arrive
    Message*        queue;           // QUEUE of them, a ring; `first` is the oldest not received
    int             first, count;
    uint16_t        firstNumber;
    Message         early[WINDOW];   // arrived before one that is still missing
    uint16_t        expected;
    bool            answer;          // something came that has to be confirmed
    uint32_t        theirClock;
    double          theirClockAt;
    float           ping;
} Peer;

typedef struct { OPXPlatformAddress to; double when; uint16_t size; uint8_t data[DATA_HEAD + OPX_NET_MAX_SIZE]; } Held;
typedef struct { OPXNetEventKind kind; int peer; uint8_t* data; size_t size; } Event;

struct OPXNet {
    OPXPlatformSocket* socket;
    bool   host;
    uint32_t version;
    int    maxPeers;
    Peer   peers[OPX_NET_MAX_PEERS];
    Event* events;
    int    eventCount, eventCapacity, eventNext;
    uint8_t* given;                  // the data of the last event handed out
    float  loss, delay;
    Held*  held;
    int    heldCount;
    uint32_t noise;                  // for losing packets
};

static uint32_t version = 1;
void opx_net_version(uint32_t v) { version = v; }

// ── Bytes ─────────────────────────────────────────────────────────────────────

static void put16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t* p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }
static uint16_t get16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t* p) { return (uint32_t)get16(p) | (uint32_t)get16(p + 2) << 16; }

static void push_event(OPXNet* n, OPXNetEventKind kind, int peer, const uint8_t* data, size_t size) {
    if (n->eventCount == n->eventCapacity) {
        const int bigger = n->eventCapacity ? n->eventCapacity * 2 : 64;
        Event* grown = realloc(n->events, sizeof(Event) * (size_t)bigger);
        if (!grown) return;
        n->events = grown;
        n->eventCapacity = bigger;
    }
    Event e = {kind, peer, NULL, size};
    if (size) {
        e.data = malloc(size);
        if (!e.data) return;
        memcpy(e.data, data, size);
    }
    n->events[n->eventCount++] = e;
}

// ── Sending ───────────────────────────────────────────────────────────────────

static void transmit(OPXNet* n, const OPXPlatformAddress* to, const uint8_t* data, size_t size) {
    if (n->loss > 0) {
        n->noise = n->noise * 1664525u + 1013904223u;
        if ((float)(n->noise >> 8) / 16777216.0f < n->loss) return;
    }
    if (n->delay <= 0) { opx_platform_socket_send(n->socket, to, data, size); return; }
    if (!n->held) n->held = malloc(sizeof(Held) * MAX_HELD);
    if (!n->held || n->heldCount == MAX_HELD) return;   // lost, as on a real network
    Held* h = &n->held[n->heldCount++];
    h->to   = *to;
    h->when = opx_platform_time() + n->delay;
    h->size = (uint16_t)size;
    memcpy(h->data, data, size);
}

static void head(const Peer* p, uint8_t* out, uint8_t kind) {
    out[0] = kind;
    put32(out + 1, p->salt);
    put32(out + 5, p->mine);
}

static void send_data(OPXNet* n, Peer* p, uint8_t kind, const uint8_t* data, size_t size, bool sure, uint16_t number, double now) {
    uint8_t packet[DATA_HEAD + OPX_NET_MAX_SIZE];
    head(p, packet, kind);
    put16(packet + HEAD, p->expected);
    put32(packet + HEAD + 2, (uint32_t)(uint64_t)(now * 1000));
    put32(packet + HEAD + 6, p->theirClock);
    const double age = (now - p->theirClockAt) * 1000;
    put16(packet + HEAD + 10, (uint16_t)(p->theirClock == 0 || age > 65534 ? 65535 : age));   // 65535: nothing to answer
    packet[HEAD + 12] = sure;
    put16(packet + HEAD + 13, number);
    if (size) memcpy(packet + DATA_HEAD, data, size);
    transmit(n, &p->address, packet, DATA_HEAD + size);
    p->spoke  = now;
    p->answer = false;
}

static void send_hello(OPXNet* n, Peer* p, double now) {
    uint8_t packet[HELLO_SIZE] = {0};
    head(p, packet, HELLO);
    put32(packet + HEAD, n->version);
    transmit(n, &p->address, packet, sizeof(packet));
    p->hello = now;
}

static void send_welcome(OPXNet* n, Peer* p) {
    uint8_t packet[HEAD];
    head(p, packet, WELCOME);
    transmit(n, &p->address, packet, sizeof(packet));
}

// ── Peers ─────────────────────────────────────────────────────────────────────

static void forget(Peer* p) {
    for (int i = 0; p->queue && i < p->count; i++) free(p->queue[(p->first + i) % QUEUE].data);
    for (int i = 0; i < WINDOW; i++) free(p->early[i].data);
    free(p->queue);
    memset(p, 0, sizeof(*p));
}

static void drop(OPXNet* n, int index, bool tell) {
    Peer* p = &n->peers[index];
    if (!p->used) return;
    if (tell)
        for (int i = 0; i < 3; i++) {   // nothing confirms it, so a few times
            uint8_t packet[HEAD];
            head(p, packet, BYE);
            opx_platform_socket_send(n->socket, &p->address, packet, sizeof(packet));
        }
    const bool known = p->open || !n->host;
    forget(p);
    if (known) push_event(n, OPX_NET_LEFT, index, NULL, 0);
}

static Peer* add_peer(OPXNet* n, int index, const OPXPlatformAddress* address, uint32_t salt) {
    Peer* p = &n->peers[index];
    memset(p, 0, sizeof(*p));
    p->queue = calloc(QUEUE, sizeof(Message));
    if (!p->queue) return NULL;
    p->used    = true;
    p->address = *address;
    p->salt    = salt;
    p->heard   = p->spoke = opx_platform_time();
    p->ping    = 0.1f;
    return p;
}

static OPXNet* make(uint16_t port, bool host) {
    OPXNet* n = calloc(1, sizeof(OPXNet));
    if (!n) return NULL;
    n->host   = host;
    n->version = version;
    n->noise  = opx_platform_random();
    n->socket = opx_platform_socket_open(port);
    if (!n->socket) {
        fprintf(stderr, "[Opxium Net] Could not open port %d: another program may be using it\n", port);
        free(n);
        return NULL;
    }
    return n;
}

OPXNet* opx_net_host(uint16_t port, int maxPeers) {
    OPXNet* n = make(port, true);
    if (n) n->maxPeers = maxPeers < 1 ? 1 : maxPeers > OPX_NET_MAX_PEERS ? OPX_NET_MAX_PEERS : maxPeers;
    return n;
}

OPXNet* opx_net_join(const char* address, uint16_t port) {
    OPXPlatformAddress to;
    OPXNet* n = make(0, false);
    if (!n) return NULL;
    n->maxPeers = 1;
    if (!opx_platform_address(address, port, &to)) {
        fprintf(stderr, "[Opxium Net] There is no computer called %s\n", address ? address : "(none)");
        opx_net_close(n);
        return NULL;
    }
    Peer* p = add_peer(n, 0, &to, opx_platform_random());
    if (!p) { opx_net_close(n); return NULL; }
    send_hello(n, p, opx_platform_time());
    return n;
}

void opx_net_close(OPXNet* n) {
    if (!n) return;
    for (int i = 0; i < OPX_NET_MAX_PEERS; i++) drop(n, i, true);
    for (int i = n->eventNext; i < n->eventCount; i++) free(n->events[i].data);
    free(n->events);
    free(n->given);
    free(n->held);
    opx_platform_socket_close(n->socket);
    free(n);
}

void opx_net_kick(OPXNet* n, int peer) {
    if (peer >= 0 && peer < OPX_NET_MAX_PEERS) drop(n, peer, true);
}

// ── Receiving ─────────────────────────────────────────────────────────────────

static void got_hello(OPXNet* n, const OPXPlatformAddress* from, const uint8_t* data, size_t size) {
    if (!n->host || size < HELLO_SIZE || get32(data + HEAD) != n->version) return;
    const uint32_t salt = get32(data + 1);
    int place = -1, pending = 0;
    for (int i = n->maxPeers - 1; i >= 0; i--) {
        Peer* p = &n->peers[i];
        if (!p->used) { place = i; continue; }
        if (opx_platform_same_address(&p->address, from) && p->salt == salt) {   // our answer was lost
            send_welcome(n, p);
            return;
        }
        if (!p->open) pending = i + 1;
    }
    if (place < 0 && pending) { forget(&n->peers[pending - 1]); place = pending - 1; }   // one that never went on
    if (place < 0) return;   // full
    Peer* p = add_peer(n, place, from, salt);
    if (!p) return;
    p->mine = opx_platform_random();
    send_welcome(n, p);
}

static void confirm(Peer* p, uint16_t upTo) {
    const uint16_t done = (uint16_t)(upTo - p->firstNumber);
    if (done > p->count || done > WINDOW) return;   // nonsense, or old
    for (int i = 0; i < done; i++) {
        free(p->queue[p->first].data);
        p->queue[p->first] = (Message){0};
        p->first = (p->first + 1) % QUEUE;
    }
    p->count      -= done;
    p->firstNumber = (uint16_t)(p->firstNumber + done);
}

static void got_data(OPXNet* n, int index, const uint8_t* data, size_t size, double now) {
    Peer* p = &n->peers[index];
    if (size < DATA_HEAD) return;
    confirm(p, get16(data + HEAD));
    const uint32_t clock = get32(data + HEAD + 2), answered = get32(data + HEAD + 6);
    const uint16_t age = get16(data + HEAD + 10);
    if (p->theirClock == 0 || (int32_t)(clock - p->theirClock) > 0) { p->theirClock = clock; p->theirClockAt = now; }
    if (age != 65535) {
        const int32_t back = (int32_t)((uint32_t)(uint64_t)(now * 1000) - answered) - age;
        if (back >= 0 && back < 10000) p->ping += ((float)back * 0.001f - p->ping) * 0.1f;
    }
    if (data[0] != DATA) return;
    const uint8_t* body = data + DATA_HEAD;
    const size_t length = size - DATA_HEAD;
    if (!data[HEAD + 12]) { push_event(n, OPX_NET_DATA, index, body, length); return; }
    p->answer = true;
    const uint16_t number = get16(data + HEAD + 13), ahead = (uint16_t)(number - p->expected);
    if (ahead >= WINDOW) return;   // had it already
    Message* slot = &p->early[number % WINDOW];
    if (!slot->under) {
        slot->data = malloc(length ? length : 1);
        if (!slot->data) return;   // it is sent again
        memcpy(slot->data, body, length);
        slot->size  = (uint16_t)length;
        slot->under = true;
    }
    for (Message* next; (next = &p->early[p->expected % WINDOW])->under; p->expected++) {
        push_event(n, OPX_NET_DATA, index, next->data, next->size);
        free(next->data);
        *next = (Message){0};
    }
}

static void receive(OPXNet* n, double now) {
    uint8_t data[2048];
    OPXPlatformAddress from;
    // So many at most, so that a flood cannot hold up the game
    for (int guard = 0; guard < 4096; guard++) {
        const int size = opx_platform_socket_receive(n->socket, &from, data, sizeof(data));
        if (size < 0) break;
        if (size < HEAD) continue;
        if (data[0] == HELLO) { got_hello(n, &from, data, (size_t)size); continue; }
        for (int i = 0; i < n->maxPeers; i++) {
            Peer* p = &n->peers[i];
            if (!p->used || p->salt != get32(data + 1) || !opx_platform_same_address(&p->address, &from)) continue;
            if (data[0] == WELCOME) {
                if (n->host || p->open) break;
                p->mine  = get32(data + 5);
                p->open  = true;
                p->heard = now;
                p->answer = true;   // tells the host at once that we are here
                push_event(n, OPX_NET_JOINED, i, NULL, 0);
                break;
            }
            if (p->mine != get32(data + 5) || (!n->host && !p->open)) break;
            p->heard = now;
            if (data[0] == BYE) { drop(n, i, false); break; }
            if (data[0] != DATA && data[0] != KEEP) break;
            if (!p->open) {   // it knows our number, so it is really at that address
                p->open = true;
                push_event(n, OPX_NET_JOINED, i, NULL, 0);
            }
            got_data(n, i, data, (size_t)size, now);
            break;
        }
    }
}

// ── Every frame ───────────────────────────────────────────────────────────────

void opx_net_update(OPXNet* n) {
    if (!n) return;
    const double now = opx_platform_time();
    int left = 0;
    for (int i = 0; i < n->heldCount; i++) {
        if (n->held[i].when > now) { if (left != i) n->held[left] = n->held[i]; left++; continue; }
        opx_platform_socket_send(n->socket, &n->held[i].to, n->held[i].data, n->held[i].size);
    }
    n->heldCount = left;

    receive(n, now);
    for (int i = 0; i < n->maxPeers; i++) {
        Peer* p = &n->peers[i];
        if (!p->used) continue;
        if (now - p->heard > TIMEOUT) { drop(n, i, false); continue; }
        if (!p->open) {
            if (!n->host && now - p->hello > 0.25) send_hello(n, p, now);
            continue;
        }
        const double again = p->ping * 1.5 + 0.03;
        for (int k = 0; k < p->count && k < WINDOW; k++) {
            Message* m = &p->queue[(p->first + k) % QUEUE];
            if (m->under && now - m->sent < again) continue;
            m->under = true;
            m->sent  = now;
            send_data(n, p, DATA, m->data, m->size, true, (uint16_t)(p->firstNumber + k), now);
        }
        if (p->answer || now - p->spoke > KEEP_EVERY) send_data(n, p, KEEP, NULL, 0, false, 0, now);
    }
}

bool opx_net_next(OPXNet* n, OPXNetEvent* out) {
    if (!n) return false;
    free(n->given);
    n->given = NULL;
    if (n->eventNext == n->eventCount) { n->eventNext = n->eventCount = 0; return false; }
    const Event e = n->events[n->eventNext++];
    n->given = e.data;
    *out = (OPXNetEvent){e.kind, e.peer, e.data, e.size};
    return true;
}

bool opx_net_send(OPXNet* n, int peer, const void* data, size_t size, bool mustArrive) {
    if (!n || size > OPX_NET_MAX_SIZE || (size > 0 && !data)) return false;
    if (peer == OPX_NET_ALL) {
        bool any = false, all = true;
        for (int i = 0; i < n->maxPeers; i++)
            if (n->peers[i].open) { any = true; all = opx_net_send(n, i, data, size, mustArrive) && all; }
        return any && all;
    }
    if (!opx_net_connected(n, peer)) return false;
    Peer* p = &n->peers[peer];
    if (!mustArrive) { send_data(n, p, DATA, data, size, false, 0, opx_platform_time()); return true; }
    if (p->count == QUEUE) return false;
    Message m = {.data = malloc(size ? size : 1), .size = (uint16_t)size};
    if (!m.data) return false;
    if (size) memcpy(m.data, data, size);
    p->queue[(p->first + p->count++) % QUEUE] = m;   // goes out with the next update
    return true;
}

bool opx_net_is_host(const OPXNet* n) { return n && n->host; }
bool opx_net_connected(const OPXNet* n, int peer) { return n && peer >= 0 && peer < n->maxPeers && n->peers[peer].open; }
float opx_net_ping(const OPXNet* n, int peer) { return opx_net_connected(n, peer) ? n->peers[peer].ping : 0; }
uint16_t opx_net_port(const OPXNet* n) { return n ? opx_platform_socket_port(n->socket) : 0; }

int opx_net_peers(const OPXNet* n) {
    int count = 0;
    for (int i = 0; n && i < n->maxPeers; i++) count += n->peers[i].open;
    return count;
}

void opx_net_simulate(OPXNet* n, float loss, float delay) {
    n->loss  = loss;
    n->delay = delay;
}
