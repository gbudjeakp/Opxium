#ifndef OPXIUM_WIDGETS_INTERNAL_H
#define OPXIUM_WIDGETS_INTERNAL_H

#include "opxium/widgets.h"

// What richtext.c and the other files of controls need of widgets.c
OPXClayUI* opx_widgets_ui(void);
OPXInput*  opx_widgets_input(void);
float      opx_widgets_take_width(void);   // what opx_ui_width asked for; 0 for nothing
float      opx_widgets_screen(void);       // how wide the screen is
float      opx_widgets_time(void);
Clay_String opx_widgets_store(const char* text, int length);
typedef struct { bool hovered, held, clicked, focused; } OPXPress;
OPXPress   opx_widgets_press(Clay_ElementId id);       // the mouse and the keys on a control of your own
const OPXUIInput* opx_widgets_in(void);
int16_t    opx_widgets_z(void);
bool       opx_widgets_over(void);        // the mouse is over a control or a panel now, whatever was pressed
void       opx_richtext_frame(void);       // a new frame: last frame's pieces are free

#endif
