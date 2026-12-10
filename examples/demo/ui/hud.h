#ifndef HUD_H
#define HUD_H

#include "opxium/opxium.h"

// Engine UI callback: declares the demo panel with Clay
void hud_draw(OpxiumEngine* engine, const OPXUIInput* input, float dt, void* userData);

#endif // HUD_H
