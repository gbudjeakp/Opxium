#ifndef OPXIUM_SAVE_PICTURE_H
#define OPXIUM_SAVE_PICTURE_H

#include "opxium/engine.h"

// The small pictures of save slots (see opx_save_take_picture). Internal: called by the engine.

void opx_save_picture_record(OpxiumEngine* engine, VkCommandBuffer cmd);   // copies engine->screen.picture
void opx_save_picture_finish(OpxiumEngine* engine);                        // after the frame was handed in: writes the file

#endif
