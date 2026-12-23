#ifndef BYTEBANDIT_MOUSE_H
#define BYTEBANDIT_MOUSE_H

#include "types.h"

typedef struct {
    int32_t dx;
    int32_t dy;
    bool left;
    bool middle;
    bool right;
} mouse_event_t;

void mouse_init(void);
bool mouse_poll(mouse_event_t *event);

#endif
