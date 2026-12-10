#ifndef DEMO_H
#define DEMO_H

#include "opxium/opxium.h"

typedef struct {
    OPXSoundHandle beep;
    float          volume;
    bool           draggingVolume;
    float          fps;
} DemoState;

void demo_init(DemoState* state, OpxiumEngine* engine);

// Engine update callback: reads input actions
void demo_update(OpxiumEngine* engine, float dt, void* userData);

#endif // DEMO_H
