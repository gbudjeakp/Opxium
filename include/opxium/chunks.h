#ifndef OPXIUM_CHUNKS_H
#define OPXIUM_CHUNKS_H

#include "math.h"

// A world too large to have all of it at once, cut in squares. Those near the players are there; the
// others are not. What is in a square is up to the game: tiles made from a seed, foes, a file.
//
//   static void* make(void* game, int x, int y) {...}               // on another thread: numbers only
//   static void  come(void* game, int x, int y, void* made) {...}   // spawn what is in it
//   static void  go(void* game, int x, int y, void* made) {...}     // keep what changed, free it
//
//   OPXChunks* chunks = opx_chunks_make(&(OPXChunkRules){.size = 512, .reach = 800, .make = make, .come = come, .go = go, .game = &game});
//   opx_chunks_update(chunks, &hero, 1);                            // every frame

typedef struct {
    float size;            // world units across
    float reach;           // a square closer than this to a player is there...
    float leave;           // ...until it is further than this; 0: reach and half a square
    int   perFrame;        // how many may come in one frame, so that none takes long; 0 = 2
    // All optional. `make` runs on another thread, so it may not use the engine, or anything the game
    // changes meanwhile; what it gives is handed to the other two. `go` frees it.
    void* (*make)(void* game, int x, int y);
    void  (*come)(void* game, int x, int y, void* made);
    void  (*go)(void* game, int x, int y, void* made);
    void* game;
} OPXChunkRules;

typedef struct OPXChunks OPXChunks;

OPXChunks* opx_chunks_make(const OPXChunkRules* rules);   // NULL out of memory
void       opx_chunks_free(OPXChunks* chunks);            // every square goes first

// The nearest come first
void opx_chunks_update(OPXChunks* chunks, const Vec2* players, int count);
// The same, but waits until every square that should be there is: when a game starts or someone is teleported
void opx_chunks_update_all(OPXChunks* chunks, const Vec2* players, int count);

bool  opx_chunks_there(const OPXChunks* chunks, Vec2 at);          // the square with this place in it
void* opx_chunks_made(const OPXChunks* chunks, int x, int y);      // what `make` gave; NULL if it is not there
int   opx_chunks_count(const OPXChunks* chunks);                   // how many are there
void  opx_chunks_at(const OPXChunks* chunks, Vec2 at, int* x, int* y);

#endif // OPXIUM_CHUNKS_H
