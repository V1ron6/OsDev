#include "framebuffer.h"
#include "x86.h"
#include "serial.h"

#define FRAMEBUFFER_PHYSICAL 0xA0000

static uint8_t *framebuffer = (uint8_t *)FRAMEBUFFER_PHYSICAL;

static void framebuffer_set_palette(uint8_t index,
                                    uint8_t red,
                                    uint8_t green,
                                    uint8_t blue) {
    outb(0x3C8, index);
    outb(0x3C9, red >> 2);
    outb(0x3C9, green >> 2);
    outb(0x3C9, blue >> 2);
}

void framebuffer_init(void) {
    framebuffer_set_palette(0, 0, 0, 0);
    framebuffer_set_palette(1, 24, 48, 96);
    framebuffer_set_palette(2, 64, 160, 255);
    framebuffer_set_palette(3, 240, 240, 240);
    framebuffer_set_palette(4, 220, 80, 80);
    framebuffer_clear(0);
    serial_puts("[FRAMEBUFFER] VGA mode 13h 320x200x8 initialized\n");
}

void framebuffer_clear(uint8_t color) {
    for (uint32_t i = 0; i < FRAMEBUFFER_WIDTH * FRAMEBUFFER_HEIGHT; i++) {
        framebuffer[i] = color;
    }
}

void framebuffer_putpixel(uint32_t x, uint32_t y, uint8_t color) {
    if (x >= FRAMEBUFFER_WIDTH || y >= FRAMEBUFFER_HEIGHT) {
        return;
    }
    framebuffer[y * FRAMEBUFFER_WIDTH + x] = color;
}

void framebuffer_fill_rect(uint32_t x, uint32_t y,
                           uint32_t width, uint32_t height,
                           uint8_t color) {
    if (x >= FRAMEBUFFER_WIDTH || y >= FRAMEBUFFER_HEIGHT) {
        return;
    }
    if (width > FRAMEBUFFER_WIDTH - x) {
        width = FRAMEBUFFER_WIDTH - x;
    }
    if (height > FRAMEBUFFER_HEIGHT - y) {
        height = FRAMEBUFFER_HEIGHT - y;
    }
    for (uint32_t row = y; row < y + height; row++) {
        for (uint32_t col = x; col < x + width; col++) {
            framebuffer[row * FRAMEBUFFER_WIDTH + col] = color;
        }
    }
}

uint32_t framebuffer_width(void) {
    return FRAMEBUFFER_WIDTH;
}

uint32_t framebuffer_height(void) {
    return FRAMEBUFFER_HEIGHT;
}
