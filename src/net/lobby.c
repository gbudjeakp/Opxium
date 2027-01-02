#include "opxium/lobby.h"
#include "../core/platform.h"
#include <stdio.h>
#include <string.h>

// First a byte that says it is the lobby's, then what it is
#define TAG 0xB3
enum { HELLO = 1, READY, LIST, START, FULL };

// Names come from another computer: whole letters only, and always an end
static void take_name(char out[OPX_LOBBY_NAME], const uint8_t* from, size_t size) {
    size_t n = 0;
    while (n < size && n < OPX_LOBBY_NAME - 1 && from[n]) { out[n] = from[n] < 32 || from[n] == 127 ? '?' : (char)from[n]; n++; }
    size_t end = n;
    while (end > 0 && ((uint8_t)out[end - 1] & 0xC0) == 0x80) end--;   // back to where the last letter begins
    if (end > 0 && (uint8_t)out[end - 1] >= 0xC0) {
        const uint8_t lead = (uint8_t)out[end - 1];
        const size_t whole = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : 2;
        if (n - (end - 1) < whole) n = end - 1;
    }
    memset(out + n, 0, OPX_LOBBY_NAME - n);
    if (n == 0) snprintf(out, OPX_LOBBY_NAME, "Player");
}

// Who there is and who is ready, to everyone; each also hears which one it is
static void tell(OPXLobby* l, OPXNet* net) {
    uint8_t out[5 + OPX_LOBBY_MOST * (1 + OPX_LOBBY_NAME)] = {TAG, LIST, (uint8_t)l->count};
    for (int i = 0; i < l->count; i++) {
        uint8_t* at = out + 5 + i * (1 + OPX_LOBBY_NAME);
        at[0] = l->players[i].ready;
        memcpy(at + 1, l->players[i].name, OPX_LOBBY_NAME);
    }
    for (int i = 1; i < l->count; i++) {
        out[3] = (uint8_t)i;
        opx_net_send(net, l->players[i].peer, out, (size_t)(5 + l->count * (1 + OPX_LOBBY_NAME)), true);
    }
}

void opx_lobby_open(OPXLobby* l, OPXNet* net, const char* name, int most) {
    memset(l, 0, sizeof(*l));
    l->most = most < 2 ? 2 : most > OPX_LOBBY_MOST ? OPX_LOBBY_MOST : most;
    take_name(l->name, (const uint8_t*)(name ? name : ""), name ? strlen(name) : 0);
    l->me = -1;
    if (!opx_net_is_host(net)) return;
    l->me = 0;
    l->count = 1;
    l->players[0].peer = -1;
    memcpy(l->players[0].name, l->name, OPX_LOBBY_NAME);
}

static int player_of(const OPXLobby* l, int peer) {
    for (int i = 1; i < l->count; i++) if (l->players[i].peer == peer) return i;
    return -1;
}

static void host_hears(OPXLobby* l, OPXNet* net, const OPXNetEvent* e) {
    int who = player_of(l, e->peer);
    if (e->data[1] == HELLO && who < 0) {
        if (l->started || l->count == l->most) {
            const uint8_t no[2] = {TAG, FULL};
            opx_net_send(net, e->peer, no, sizeof(no), true);
            return;
        }
        who = l->count++;
        memset(&l->players[who], 0, sizeof(l->players[who]));
        l->players[who].peer = e->peer;
        take_name(l->players[who].name, e->data + 2, e->size - 2);
        tell(l, net);
    } else if (e->data[1] == READY && who > 0 && e->size >= 3 && !l->started) {
        l->players[who].ready = e->data[2] != 0;
        tell(l, net);
    }
}

static void guest_hears(OPXLobby* l, const OPXNetEvent* e) {
    if (e->data[1] == FULL) l->full = true;
    if (e->data[1] == START && e->size >= 6 && l->me >= 0) {
        l->seed = (uint32_t)e->data[2] | (uint32_t)e->data[3] << 8 | (uint32_t)e->data[4] << 16 | (uint32_t)e->data[5] << 24;
        l->started = true;
    }
    if (e->data[1] != LIST || e->size < 5) return;
    const int count = e->data[2], me = e->data[3];
    if (count > OPX_LOBBY_MOST || me >= count || e->size != (size_t)(5 + count * (1 + OPX_LOBBY_NAME))) return;
    l->count = count;
    l->me = me;
    for (int i = 0; i < count; i++) {
        const uint8_t* at = e->data + 5 + i * (1 + OPX_LOBBY_NAME);
        l->players[i].ready = at[0] != 0;
        l->players[i].peer = i == 0 ? 0 : -1;
        take_name(l->players[i].name, at + 1, OPX_LOBBY_NAME);
    }
}

bool opx_lobby_event(OPXLobby* l, OPXNet* net, const OPXNetEvent* e) {
    const bool host = opx_net_is_host(net);
    if (e->kind == OPX_NET_JOINED && !host) {
        uint8_t hello[2 + OPX_LOBBY_NAME] = {TAG, HELLO};
        memcpy(hello + 2, l->name, OPX_LOBBY_NAME);
        opx_net_send(net, 0, hello, sizeof(hello), true);
    }
    if (e->kind == OPX_NET_LEFT && host && !l->started) {   // once it has begun the numbers stay as they are
        const int who = player_of(l, e->peer);
        if (who > 0) {
            memmove(&l->players[who], &l->players[who + 1], sizeof(l->players[0]) * (size_t)(l->count - who - 1));
            l->count--;
            tell(l, net);
        }
    }
    if (e->kind != OPX_NET_DATA || e->size < 2 || e->data[0] != TAG) return false;   // joining and leaving are the game's to hear too
    if (host) host_hears(l, net, e);
    else if (e->peer == 0) guest_hears(l, e);
    return true;
}

void opx_lobby_ready(OPXLobby* l, OPXNet* net, bool ready) {
    if (l->me < 0 || l->started) return;
    l->players[l->me].ready = ready;
    const uint8_t out[3] = {TAG, READY, ready};
    if (opx_net_is_host(net)) tell(l, net);
    else opx_net_send(net, 0, out, sizeof(out), true);
}

bool opx_lobby_all_ready(const OPXLobby* l) {
    for (int i = 0; i < l->count; i++) if (!l->players[i].ready) return false;
    return l->count > 1;
}

void opx_lobby_start(OPXLobby* l, OPXNet* net) {
    if (l->started || !opx_net_is_host(net)) return;
    l->seed = opx_platform_random();
    l->started = true;
    const uint8_t out[6] = {TAG, START, (uint8_t)l->seed, (uint8_t)(l->seed >> 8), (uint8_t)(l->seed >> 16), (uint8_t)(l->seed >> 24)};
    for (int i = 1; i < l->count; i++) opx_net_send(net, l->players[i].peer, out, sizeof(out), true);
}
