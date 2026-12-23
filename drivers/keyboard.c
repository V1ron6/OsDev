#include "keyboard.h"
#include "irq.h"
#include "x86.h"
#include "serial.h"

#define KEYBOARD_DATA_PORT 0x60
#define KEYBOARD_STATUS_PORT 0x64
#define KEYBOARD_BUFFER_SIZE 128

static keyboard_event_t keyboard_buffer[KEYBOARD_BUFFER_SIZE];
static uint32_t keyboard_head;
static uint32_t keyboard_tail;
static bool keyboard_shift;
static bool keyboard_ctrl;
static bool keyboard_alt;
static bool keyboard_e0;

static char keyboard_map_plain(uint8_t scancode) {
    static const char map[128] = {
        [0x01] = 27, [0x02] = '1', [0x03] = '2', [0x04] = '3',
        [0x05] = '4', [0x06] = '5', [0x07] = '6', [0x08] = '7',
        [0x09] = '8', [0x0A] = '9', [0x0B] = '0', [0x0C] = '-',
        [0x0D] = '=', [0x0E] = '\b', [0x0F] = '\t',
        [0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r',
        [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
        [0x18] = 'o', [0x19] = 'p', [0x1A] = '[', [0x1B] = ']',
        [0x1C] = '\n', [0x1E] = 'a', [0x1F] = 's', [0x20] = 'd',
        [0x21] = 'f', [0x22] = 'g', [0x23] = 'h', [0x24] = 'j',
        [0x25] = 'k', [0x26] = 'l', [0x27] = ';', [0x28] = '\'',
        [0x29] = '`', [0x2B] = '\\', [0x2C] = 'z', [0x2D] = 'x',
        [0x2E] = 'c', [0x2F] = 'v', [0x30] = 'b', [0x31] = 'n',
        [0x32] = 'm', [0x33] = ',', [0x34] = '.', [0x35] = '/',
        [0x39] = ' ',
    };
    return scancode < sizeof(map) ? map[scancode] : 0;
}

static char keyboard_map_shifted(uint8_t scancode) {
    static const char map[128] = {
        [0x02] = '!', [0x03] = '@', [0x04] = '#', [0x05] = '$',
        [0x06] = '%', [0x07] = '^', [0x08] = '&', [0x09] = '*',
        [0x0A] = '(', [0x0B] = ')', [0x0C] = '_', [0x0D] = '+',
        [0x10] = 'Q', [0x11] = 'W', [0x12] = 'E', [0x13] = 'R',
        [0x14] = 'T', [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I',
        [0x18] = 'O', [0x19] = 'P', [0x1A] = '{', [0x1B] = '}',
        [0x1E] = 'A', [0x1F] = 'S', [0x20] = 'D', [0x21] = 'F',
        [0x22] = 'G', [0x23] = 'H', [0x24] = 'J', [0x25] = 'K',
        [0x26] = 'L', [0x27] = ':', [0x28] = '"', [0x29] = '~',
        [0x2B] = '|', [0x2C] = 'Z', [0x2D] = 'X', [0x2E] = 'C',
        [0x2F] = 'V', [0x30] = 'B', [0x31] = 'N', [0x32] = 'M',
        [0x33] = '<', [0x34] = '>', [0x35] = '?',
    };
    return scancode < sizeof(map) ? map[scancode] : 0;
}

static void keyboard_queue(const keyboard_event_t *event) {
    uint32_t next = (keyboard_tail + 1) % KEYBOARD_BUFFER_SIZE;
    if (next == keyboard_head) {
        return;
    }
    keyboard_buffer[keyboard_tail] = *event;
    keyboard_tail = next;
}

static void keyboard_handler(uint8_t irq) {
    uint8_t scancode;

    (void)irq;
    if ((inb(KEYBOARD_STATUS_PORT) & 0x01) == 0) {
        return;
    }
    scancode = inb(KEYBOARD_DATA_PORT);

    if (scancode == 0xE0) {
        keyboard_e0 = true;
        return;
    }

    bool pressed = (scancode & 0x80) == 0;
    uint8_t make_code = scancode & 0x7F;

    if (make_code == 0x2A || make_code == 0x36) {
        keyboard_shift = pressed;
    } else if (make_code == 0x1D) {
        keyboard_ctrl = pressed;
    } else if (make_code == 0x38) {
        keyboard_alt = pressed;
    } else if (pressed) {
        char ascii = keyboard_shift ?
                     keyboard_map_shifted(make_code) :
                     keyboard_map_plain(make_code);
        keyboard_event_t event = {
            .scancode = make_code,
            .ascii = ascii,
            .pressed = true,
            .shift = keyboard_shift,
            .ctrl = keyboard_ctrl,
            .alt = keyboard_alt,
        };
        keyboard_queue(&event);
    }
    keyboard_e0 = false;
}

void keyboard_init(void) {
    keyboard_head = 0;
    keyboard_tail = 0;
    keyboard_shift = false;
    keyboard_ctrl = false;
    keyboard_alt = false;
    keyboard_e0 = false;
    irq_install_handler(1, keyboard_handler);
    irq_enable(1);
    serial_puts("[KEYBOARD] PS/2 controller IRQ1 enabled\n");
}

bool keyboard_poll(keyboard_event_t *event) {
    if (event == NULL || keyboard_head == keyboard_tail) {
        return false;
    }
    *event = keyboard_buffer[keyboard_head];
    keyboard_head = (keyboard_head + 1) % KEYBOARD_BUFFER_SIZE;
    return true;
}
