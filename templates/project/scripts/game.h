#ifndef GAME_H
#define GAME_H

#include "opxium/opxium.h"

// Engine update callback: runs once per frame after input is polled
void game_update(OpxiumEngine* engine, float dt, void* userData);

#endif // GAME_H
