#ifndef OPXIUM_NET_H
#define OPXIUM_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Playing together over a network: one computer is the host, the others join it. Messages are bytes
// of yours, sent over UDP. Those that must arrive are sent again until they do, in order; the others
// may be lost, which suits places that change all the time.
//
//   OPXNet* net = opx_net_host(7777, 4);                     // or opx_net_join("192.168.1.20", 7777)
//   every frame:
//   opx_net_update(net);
//   OPXNetEvent e;
//   while (opx_net_next(net, &e)) {
//       if (e.kind == OPX_NET_JOINED) ...                    // for who joins: peer 0 is the host
//       if (e.kind == OPX_NET_LEFT) ...
//       if (e.kind == OPX_NET_DATA) read_message(e.peer, e.data, e.size);
//   }
//   opx_net_send(net, OPX_NET_ALL, &msg, sizeof(msg), true);
//
// What arrives comes from another computer, and may be anything: check every size and number before
// using it. Nothing is encrypted, so send no passwords. There are no servers of Opxium's: players on
// one network can join at once; over the internet the host has to open the (UDP) port on the router.

#define OPX_NET_MAX_PEERS 32
#define OPX_NET_MAX_SIZE  1100   // bytes in one message
#define OPX_NET_ALL       (-1)

typedef struct OPXNet OPXNet;

typedef enum { OPX_NET_JOINED, OPX_NET_LEFT, OPX_NET_DATA } OPXNetEventKind;

typedef struct {
    OPXNetEventKind kind;
    int             peer;    // who: for the host 0 and up; for who joined always 0, the host
    const uint8_t*  data;    // until the next opx_net_next
    size_t          size;
} OPXNetEvent;

// Only computers with the same number can play together: change it when the messages change.
// Set it before hosting or joining.
void opx_net_version(uint32_t gameAndVersion);

// NULL, with a message, if the port is taken or the name is not known. Port 0 takes any free one.
OPXNet* opx_net_host(uint16_t port, int maxPeers);
OPXNet* opx_net_join(const char* address, uint16_t port);   // JOINED comes when the host has answered, LEFT if it does not
void    opx_net_close(OPXNet* net);      // tells the others

void opx_net_update(OPXNet* net);
bool opx_net_next(OPXNet* net, OPXNetEvent* out);
// False if it is too long, nobody is there, or too much is waiting to arrive
bool opx_net_send(OPXNet* net, int peer, const void* data, size_t size, bool mustArrive);
void opx_net_kick(OPXNet* net, int peer);

bool     opx_net_is_host(const OPXNet* net);
bool     opx_net_connected(const OPXNet* net, int peer);
int      opx_net_peers(const OPXNet* net);               // how many are connected
float    opx_net_ping(const OPXNet* net, int peer);      // seconds there and back
uint16_t opx_net_port(const OPXNet* net);

// Makes the network worse, to try the game on a bad one: loses this part (0 to 1) of what is sent,
// and holds the rest back this many seconds
void opx_net_simulate(OPXNet* net, float loss, float delay);

// ── The same game on every computer ───────────────────────────────────────────
// Rollback: only the players' input is sent. Each computer runs the whole game, guesses that the
// others go on doing what they did, and when it guessed wrong goes back and does those frames again.
// Nobody waits, also in a fast game.
//
// For this the game must be one struct without pointers that one function moves on by one frame, from
// that struct and the input alone: no clock, no shared random numbers (keep an OPXRandom in the
// struct), no drawing and no sound. The same program on the same kind of processor then gives the
// same result; sin, cos and the like can differ in the last digit between systems, so between
// different ones compare opx_rollback_hash now and then.
//
//   OPXRollback* rb = opx_rollback_make(&(OPXRollbackGame){.state = &world, .size = sizeof(world),
//                         .inputSize = sizeof(Pad), .players = 2, .me = me, .step = world_step});
//   for every event:  if (!opx_rollback_event(rb, &e)) ...;      // not its own: yours
//   each fixed step:  opx_rollback_frame(rb, &myPad);  opx_rollback_send(rb, net);

#define OPX_ROLLBACK_PLAYERS 8
#define OPX_ROLLBACK_FRAMES  12    // how far it can go back

typedef struct {
    void*  state;
    size_t size;
    size_t inputSize;      // at most 32 bytes
    int    players, me;
    int    delay;          // frames between a press and what it does: 2 hides most of a short ping
    // `inputs` is players * inputSize bytes, player 0 first. `again` is true when a frame is done over.
    void (*step)(void* state, const void* inputs, bool again, void* data);
    void*  data;
} OPXRollbackGame;

typedef struct OPXRollback OPXRollback;
OPXRollback* opx_rollback_make(const OPXRollbackGame* game);
void         opx_rollback_free(OPXRollback* rb);

// One frame on, with this player's input. False if it had to wait for the others: call again next time.
bool opx_rollback_frame(OPXRollback* rb, const void* input);
// What another player did in a frame; each may come more than once and in any order
void opx_rollback_input(OPXRollback* rb, int player, int frame, const void* input);

// Sends and reads the input by itself. The host passes on what everyone did. Returns false for an
// event that is the game's own.  Call _send once each frame, and _event for every event.
void opx_rollback_send(OPXRollback* rb, OPXNet* net);
bool opx_rollback_event(OPXRollback* rb, const OPXNetEvent* event);

int      opx_rollback_now(const OPXRollback* rb);        // the frame that comes next
int      opx_rollback_sure(const OPXRollback* rb);       // up to here everyone's input is known
// A number made of the whole state at a frame that is sure and not long ago; 0 if it is not kept. If
// two computers have different ones, they are no longer playing the same game.
uint32_t opx_rollback_hash(const OPXRollback* rb, int frame);

#endif // OPXIUM_NET_H
