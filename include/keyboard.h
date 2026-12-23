#ifndef BYTEBANDIT_KEYBOARD_H
#define BYTEBANDIT_KEYBOARD_H

#include "types.h"

typedef struct {
    uint8_t scancode;
    char ascii;
    bool pressed;
    bool shift;
    bool ctrl;
    bool alt;
} keyboard_event_t;

void keyboard_init(void);
bool keyboard_poll(keyboard_event_t *event);

#endif
