#ifndef HUD_H
#define HUD_H

#include "opxium/opxium.h"

// Engine UI callback: declare Clay elements here
void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData);

#endif // HUD_H
