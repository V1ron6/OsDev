#ifndef BYTEBANDIT_FRAMEBUFFER_H
#define BYTEBANDIT_FRAMEBUFFER_H

#include "types.h"

#define FRAMEBUFFER_WIDTH 320
#define FRAMEBUFFER_HEIGHT 200
#define FRAMEBUFFER_BPP 8

void framebuffer_init(void);
void framebuffer_clear(uint8_t color);
void framebuffer_putpixel(uint32_t x, uint32_t y, uint8_t color);
void framebuffer_fill_rect(uint32_t x, uint32_t y,
                           uint32_t width, uint32_t height,
                           uint8_t color);
uint32_t framebuffer_width(void);
uint32_t framebuffer_height(void);

#endif
