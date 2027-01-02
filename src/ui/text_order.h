#ifndef OPXIUM_TEXT_ORDER_H
#define OPXIUM_TEXT_ORDER_H

#include <stdbool.h>
#include <stdint.h>

#define OPX_TEXT_LINE_MAX 1024   // letters in one line whose order has to be worked out

bool     opx_text_needs_order(const char* text, int length);   // may have letters that go from right to left
bool     opx_text_is_mark(uint32_t code);                      // stands on the letter before it, and takes no room
uint32_t opx_text_unshaped(uint32_t code);                     // the plain letter of a joined Arabic one, or 0

#endif
