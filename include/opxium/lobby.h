#ifndef OPXIUM_LOBBY_H
#define OPXIUM_LOBBY_H

#include "net.h"

// The room before a game over the network: who is there, who is ready, and everyone starting at once
// with the same seed. The host decides; the others see what it says.
//
//   OPXLobby lobby;
//   opx_lobby_open(&lobby, net, "Ana", 4);
//   for every event:  if (!opx_lobby_event(&lobby, net, &e)) ...;      // not its own: yours
//   opx_lobby_ready(&lobby, net, true);
//   if (opx_lobby_all_ready(&lobby) && opx_net_is_host(net)) opx_lobby_start(&lobby, net);
//   if (lobby.started) begin(lobby.seed, lobby.count, lobby.me);       // on every computer

#define OPX_LOBBY_MOST 8
#define OPX_LOBBY_NAME 24

typedef struct {
    struct { char name[OPX_LOBBY_NAME]; bool ready; int peer; } players[OPX_LOBBY_MOST];   // 0 is the host. `peer`: for the host only
    int      count, most;
    int      me;               // -1 until the host has let you in
    bool     started, full;    // full: the host had no place, or had begun
    uint32_t seed;
    char     name[OPX_LOBBY_NAME];
} OPXLobby;

void opx_lobby_open(OPXLobby* lobby, OPXNet* net, const char* name, int most);   // straight after hosting or joining
bool opx_lobby_event(OPXLobby* lobby, OPXNet* net, const OPXNetEvent* event);    // false: not for the lobby
void opx_lobby_ready(OPXLobby* lobby, OPXNet* net, bool ready);
bool opx_lobby_all_ready(const OPXLobby* lobby);                                 // two or more, and all of them are
void opx_lobby_start(OPXLobby* lobby, OPXNet* net);                              // the host only

#endif // OPXIUM_LOBBY_H
