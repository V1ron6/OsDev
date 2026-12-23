#include "mouse.h"
#include "irq.h"
#include "x86.h"
#include "serial.h"

#define PS2_DATA_PORT 0x60
#define PS2_STATUS_PORT 0x64
#define PS2_COMMAND_PORT 0x64
#define MOUSE_BUFFER_SIZE 64

static mouse_event_t mouse_buffer[MOUSE_BUFFER_SIZE];
static uint32_t mouse_head;
static uint32_t mouse_tail;
static uint8_t mouse_packet[3];
static uint32_t mouse_packet_index;

static void ps2_wait_write(void) {
    for (uint32_t i = 0; i < 100000; i++) {
        if ((inb(PS2_STATUS_PORT) & 0x02) == 0) {
            return;
        }
    }
}

static void ps2_wait_read(void) {
    for (uint32_t i = 0; i < 100000; i++) {
        if ((inb(PS2_STATUS_PORT) & 0x01) != 0) {
            return;
        }
    }
}

static void ps2_write_controller(uint8_t command) {
    ps2_wait_write();
    outb(PS2_COMMAND_PORT, command);
}

static void ps2_write_mouse(uint8_t value) {
    ps2_wait_write();
    outb(PS2_COMMAND_PORT, 0xD4);
    ps2_wait_write();
    outb(PS2_DATA_PORT, value);
}

static void mouse_queue_packet(void) {
    uint8_t byte0 = mouse_packet[0];
    uint8_t byte1 = mouse_packet[1];
    uint8_t byte2 = mouse_packet[2];
    int32_t dx = byte1;
    int32_t dy = byte2;

    if (byte0 & 0x10) {
        dx -= 256;
    }
    if (byte0 & 0x20) {
        dy -= 256;
    }

    mouse_event_t event = {
        .dx = dx,
        .dy = dy,
        .left = (byte0 & 0x01) != 0,
        .middle = (byte0 & 0x04) != 0,
        .right = (byte0 & 0x02) != 0,
    };
    uint32_t next = (mouse_tail + 1) % MOUSE_BUFFER_SIZE;
    if (next != mouse_head) {
        mouse_buffer[mouse_tail] = event;
        mouse_tail = next;
    }
}

static void mouse_handler(uint8_t irq) {
    uint8_t byte;

    (void)irq;
    if ((inb(PS2_STATUS_PORT) & 0x01) == 0) {
        return;
    }
    byte = inb(PS2_DATA_PORT);

    if (mouse_packet_index == 0 && (byte & 0x08) == 0) {
        return;
    }
    mouse_packet[mouse_packet_index++] = byte;
    if (mouse_packet_index == 3) {
        mouse_packet_index = 0;
        mouse_queue_packet();
    }
}

void mouse_init(void) {
    uint8_t config;

    mouse_head = 0;
    mouse_tail = 0;
    mouse_packet_index = 0;

    ps2_write_controller(0xA7);
    ps2_write_controller(0xA8);
    ps2_write_controller(0xAD);

    ps2_write_controller(0x20);
    ps2_wait_read();
    config = inb(PS2_DATA_PORT);
    config |= 0x03;
    config &= (uint8_t)~0x40;
    ps2_write_controller(0x60);
    ps2_wait_write();
    outb(PS2_DATA_PORT, config);

    ps2_write_controller(0xAE);
    ps2_write_mouse(0xF6);
    ps2_wait_read();
    (void)inb(PS2_DATA_PORT);
    ps2_write_mouse(0xF4);
    ps2_wait_read();
    (void)inb(PS2_DATA_PORT);

    while (inb(PS2_STATUS_PORT) & 0x01) {
        (void)inb(PS2_DATA_PORT);
    }

    irq_install_handler(12, mouse_handler);
    irq_enable(12);
    serial_puts("[MOUSE] PS/2 pointing device IRQ12 enabled\n");
}

bool mouse_poll(mouse_event_t *event) {
    if (event == NULL || mouse_head == mouse_tail) {
        return false;
    }
    *event = mouse_buffer[mouse_head];
    mouse_head = (mouse_head + 1) % MOUSE_BUFFER_SIZE;
    return true;
}
