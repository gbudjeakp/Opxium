#ifndef HUD_H
#define HUD_H

#include "opxium/opxium.h"

// UI callback: draws the score and hints on top of the world with Clay. userData is the Game.
void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData);

#endif // HUD_H
