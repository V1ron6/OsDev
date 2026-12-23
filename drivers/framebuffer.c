#include "framebuffer.h"
#include "x86.h"
#include "serial.h"
#include <string.h>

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
    memset(framebuffer, 0, FRAMEBUFFER_WIDTH * FRAMEBUFFER_HEIGHT);
    serial_puts("[FRAMEBUFFER] VGA mode 13h 320x200x8 initialized\n");
}

void framebuffer_clear(uint8_t color) {
    for (uint32_t i = 0; i < FRAMEBUFFER_WIDTH * FRAMEBUFFER_HEIGHT; i++) {
        framebuffer[i] = color;
    }
}

static const uint8_t *framebuffer_glyph(char character) {
    static const uint8_t empty[7] = {0, 0, 0, 0, 0, 0, 0};
    static const uint8_t glyph_a[7] = {0x00,0x1C,0x36,0x36,0x7F,0x63,0x63};
    static const uint8_t glyph_b[7] = {0x7E,0x63,0x63,0x7E,0x63,0x63,0x7E};
    static const uint8_t glyph_c[7] = {0x3E,0x63,0x60,0x60,0x60,0x63,0x3E};
    static const uint8_t glyph_d[7] = {0x7C,0x66,0x63,0x63,0x63,0x66,0x7C};
    static const uint8_t glyph_e[7] = {0x7F,0x60,0x60,0x7C,0x60,0x60,0x7F};
    static const uint8_t glyph_f[7] = {0x7F,0x60,0x60,0x7C,0x60,0x60,0x60};
    static const uint8_t glyph_g[7] = {0x3E,0x63,0x60,0x67,0x63,0x63,0x3E};
    static const uint8_t glyph_h[7] = {0x63,0x63,0x63,0x7F,0x63,0x63,0x63};
    static const uint8_t glyph_i[7] = {0x3E,0x08,0x08,0x08,0x08,0x08,0x3E};
    static const uint8_t glyph_j[7] = {0x1F,0x06,0x06,0x06,0x66,0x66,0x3C};
    static const uint8_t glyph_k[7] = {0x63,0x66,0x6C,0x78,0x6C,0x66,0x63};
    static const uint8_t glyph_l[7] = {0x60,0x60,0x60,0x60,0x60,0x60,0x7F};
    static const uint8_t glyph_m[7] = {0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63};
    static const uint8_t glyph_n[7] = {0x63,0x73,0x7B,0x7F,0x6F,0x67,0x63};
    static const uint8_t glyph_o[7] = {0x3E,0x63,0x63,0x63,0x63,0x63,0x3E};
    static const uint8_t glyph_p[7] = {0x7E,0x63,0x63,0x7E,0x60,0x60,0x60};
    static const uint8_t glyph_q[7] = {0x3E,0x63,0x63,0x63,0x6B,0x66,0x3D};
    static const uint8_t glyph_r[7] = {0x7E,0x63,0x63,0x7E,0x6C,0x66,0x63};
    static const uint8_t glyph_s[7] = {0x3E,0x60,0x60,0x3E,0x03,0x03,0x7E};
    static const uint8_t glyph_t[7] = {0x7F,0x08,0x08,0x08,0x08,0x08,0x08};
    static const uint8_t glyph_u[7] = {0x63,0x63,0x63,0x63,0x63,0x63,0x3E};
    static const uint8_t glyph_v[7] = {0x63,0x63,0x63,0x63,0x36,0x36,0x1C};
    static const uint8_t glyph_w[7] = {0x63,0x63,0x6B,0x7F,0x7F,0x77,0x63};
    static const uint8_t glyph_x[7] = {0x63,0x36,0x1C,0x08,0x1C,0x36,0x63};
    static const uint8_t glyph_y[7] = {0x63,0x63,0x36,0x1C,0x08,0x08,0x08};
    static const uint8_t glyph_z[7] = {0x7F,0x06,0x0C,0x18,0x30,0x60,0x7F};
    static const uint8_t glyph_0[7] = {0x3E,0x63,0x73,0x7B,0x6F,0x63,0x3E};
    static const uint8_t glyph_1[7] = {0x08,0x18,0x08,0x08,0x08,0x08,0x1C};
    static const uint8_t glyph_2[7] = {0x3E,0x63,0x06,0x1C,0x30,0x60,0x7F};
    static const uint8_t glyph_3[7] = {0x7E,0x03,0x03,0x3E,0x03,0x03,0x7E};
    static const uint8_t glyph_4[7] = {0x06,0x0E,0x1E,0x36,0x7F,0x06,0x06};
    static const uint8_t glyph_5[7] = {0x7F,0x60,0x60,0x7E,0x03,0x03,0x7E};
    static const uint8_t glyph_6[7] = {0x3E,0x60,0x60,0x7E,0x63,0x63,0x3E};
    static const uint8_t glyph_7[7] = {0x7F,0x03,0x06,0x0C,0x18,0x18,0x18};
    static const uint8_t glyph_8[7] = {0x3E,0x63,0x63,0x3E,0x63,0x63,0x3E};
    static const uint8_t glyph_9[7] = {0x3E,0x63,0x63,0x3F,0x03,0x03,0x3E};

    if (character >= 'a' && character <= 'z') {
        character = (char)(character - 'a' + 'A');
    }
    switch (character) {
        case 'A': return glyph_a; case 'B': return glyph_b;
        case 'C': return glyph_c; case 'D': return glyph_d;
        case 'E': return glyph_e; case 'F': return glyph_f;
        case 'G': return glyph_g; case 'H': return glyph_h;
        case 'I': return glyph_i; case 'J': return glyph_j;
        case 'K': return glyph_k; case 'L': return glyph_l;
        case 'M': return glyph_m; case 'N': return glyph_n;
        case 'O': return glyph_o; case 'P': return glyph_p;
        case 'Q': return glyph_q; case 'R': return glyph_r;
        case 'S': return glyph_s; case 'T': return glyph_t;
        case 'U': return glyph_u; case 'V': return glyph_v;
        case 'W': return glyph_w; case 'X': return glyph_x;
        case 'Y': return glyph_y; case 'Z': return glyph_z;
        case '0': return glyph_0; case '1': return glyph_1;
        case '2': return glyph_2; case '3': return glyph_3;
        case '4': return glyph_4; case '5': return glyph_5;
        case '6': return glyph_6; case '7': return glyph_7;
        case '8': return glyph_8; case '9': return glyph_9;
        default: return empty;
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

void framebuffer_flip(void) {
    (void)framebuffer;
}

void framebuffer_draw_char(uint32_t x, uint32_t y,
                           char character, uint8_t foreground,
                           uint8_t background) {
    const uint8_t *glyph = framebuffer_glyph(character);

    for (uint32_t row = 0; row < 7; row++) {
        for (uint32_t col = 0; col < 7; col++) {
            uint8_t color = (glyph[row] & (1u << (6 - col))) ?
                            foreground : background;
            framebuffer_putpixel(x + col, y + row, color);
        }
    }
}

void framebuffer_draw_string(uint32_t x, uint32_t y,
                             const char *text, uint8_t foreground,
                             uint8_t background) {
    if (text == NULL) {
        return;
    }
    while (*text != '\0') {
        if (*text == '\n') {
            x = 0;
            y += 8;
        } else {
            framebuffer_draw_char(x, y, *text, foreground, background);
            x += 8;
        }
        text++;
    }
}
