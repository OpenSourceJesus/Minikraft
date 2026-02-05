/* PS/2 Mouse driver */

#include "mouse.h"
#include "vga.h"

/* I/O ports */
#define MOUSE_DATA_PORT    0x60
#define MOUSE_STATUS_PORT  0x64
#define MOUSE_COMMAND_PORT 0x64

/* PS/2 Controller Commands */
#define PS2_CMD_READ_CONFIG    0x20
#define PS2_CMD_WRITE_CONFIG   0x60
#define PS2_CMD_DISABLE_MOUSE  0xA7
#define PS2_CMD_ENABLE_MOUSE   0xA8
#define PS2_CMD_TEST_MOUSE     0xA9
#define PS2_CMD_WRITE_MOUSE    0xD4

/* Mouse Commands */
#define MOUSE_CMD_RESET        0xFF
#define MOUSE_CMD_RESEND       0xFE
#define MOUSE_CMD_SET_DEFAULTS 0xF6
#define MOUSE_CMD_DISABLE_DATA 0xF5
#define MOUSE_CMD_ENABLE_DATA  0xF4
#define MOUSE_CMD_SET_SAMPLE   0xF3
#define MOUSE_CMD_GET_DEVICE   0xF2
#define MOUSE_CMD_SET_STREAM   0xEA
#define MOUSE_CMD_STATUS_REQ   0xE9
#define MOUSE_CMD_SET_RESOL    0xE8
#define MOUSE_CMD_SET_SCALE11  0xE6
#define MOUSE_CMD_SET_SCALE21  0xE7

/* Mouse Response Codes */
#define MOUSE_ACK              0xFA
#define MOUSE_TEST_PASS        0xAA

static mouse_state_t mouse_state = {0, 0, 0, 0, 0};

/* Static buffer for receiving mouse packets */
static unsigned char mouse_packet[3];
static int mouse_packet_index = 0;
static int mouse_packet_ready = 0;

/* I/O port functions */
static inline unsigned char inb(unsigned short port) {
    unsigned char value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outb(unsigned short port, unsigned char value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

/* Wait for input buffer to be ready (not full) */
static void wait_input_ready(void) {
    unsigned timeout = 100000;
    while (timeout--) {
        if (!(inb(MOUSE_STATUS_PORT) & 0x02)) {
            return;
        }
    }
}

/* Wait for output buffer to have data */
static void wait_output_ready(void) {
    unsigned timeout = 100000;
    while (timeout--) {
        if (inb(MOUSE_STATUS_PORT) & 0x01) {
            return;
        }
    }
}

/* Send command to mouse */
static void mouse_write(unsigned char value) {
    wait_input_ready();
    outb(MOUSE_COMMAND_PORT, PS2_CMD_WRITE_MOUSE);
    wait_input_ready();
    outb(MOUSE_DATA_PORT, value);
}

/* Read byte from mouse */
static unsigned char mouse_read(void) {
    wait_output_ready();
    return inb(MOUSE_DATA_PORT);
}

/* Wait for mouse ACK */
static int mouse_wait_ack(void) {
    unsigned timeout = 100000;
    while (timeout--) {
        if (inb(MOUSE_STATUS_PORT) & 0x01) {
            unsigned char response = inb(MOUSE_DATA_PORT);
            if (response == MOUSE_ACK) {
                return 1;
            }
        }
    }
    return 0;
}

void mouse_init(void) {
    unsigned char config;
    
    /* Initialize mouse state */
    mouse_state.x = VGA_WIDTH / 2;  /* Start at center of screen */
    mouse_state.y = VGA_HEIGHT / 2;
    mouse_state.buttons = 0;
    mouse_state.delta_x = 0;
    mouse_state.delta_y = 0;
    mouse_packet_index = 0;
    mouse_packet_ready = 0;
    
    /* Disable mouse */
    wait_input_ready();
    outb(MOUSE_COMMAND_PORT, PS2_CMD_DISABLE_MOUSE);
    
    /* Clear any pending data */
    while (inb(MOUSE_STATUS_PORT) & 0x01) {
        inb(MOUSE_DATA_PORT);
    }
    
    /* Enable mouse */
    wait_input_ready();
    outb(MOUSE_COMMAND_PORT, PS2_CMD_ENABLE_MOUSE);
    
    /* Read configuration byte */
    wait_input_ready();
    outb(MOUSE_COMMAND_PORT, PS2_CMD_READ_CONFIG);
    wait_output_ready();
    config = inb(MOUSE_DATA_PORT);
    
    /* Enable mouse interrupt and translation */
    config |= 0x02;  /* Enable mouse interrupt */
    config |= 0x40;  /* Enable mouse translation (optional) */
    
    /* Write configuration back */
    wait_input_ready();
    outb(MOUSE_COMMAND_PORT, PS2_CMD_WRITE_CONFIG);
    wait_input_ready();
    outb(MOUSE_DATA_PORT, config);
    
    /* Set mouse to default settings */
    mouse_write(MOUSE_CMD_SET_DEFAULTS);
    mouse_wait_ack();
    
    /* Enable data reporting */
    mouse_write(MOUSE_CMD_ENABLE_DATA);
    mouse_wait_ack();
}

/* Process mouse packets from the data port */
static void mouse_process_packet(void) {
    /* Check if data is available */
    unsigned char status = inb(MOUSE_STATUS_PORT);
    if (!(status & 0x01)) {
        return;
    }
    
    /* Check if data is from mouse (bit 5 of status port: 1 = mouse, 0 = keyboard) */
    if (!(status & 0x20)) {
        /* Data is from keyboard, not mouse - ignore */
        inb(MOUSE_DATA_PORT);  /* Read and discard */
        return;
    }
    
    unsigned char data = inb(MOUSE_DATA_PORT);
    
    /* Check if this looks like the start of a mouse packet (bit 3 always set) */
    if (mouse_packet_index == 0) {
        if (data & 0x08) {
            /* This looks like a valid first byte */
            mouse_packet[0] = data;
            mouse_packet_index = 1;
        }
        /* Otherwise ignore - might be garbage */
    } else {
        /* Collect remaining bytes */
        mouse_packet[mouse_packet_index] = data;
        mouse_packet_index++;
        
        if (mouse_packet_index >= 3) {
            /* Complete packet received */
            mouse_packet_ready = 1;
            mouse_packet_index = 0;
        }
    }
}

void mouse_update(void) {
    /* Reset delta values at start of update */
    mouse_state.delta_x = 0;
    mouse_state.delta_y = 0;
    
    /* Process available mouse data */
    int max_packets = 10;  /* Limit processing to avoid infinite loops */
    while (max_packets-- > 0 && (inb(MOUSE_STATUS_PORT) & 0x01)) {
        mouse_process_packet();
        
        if (!mouse_packet_ready) {
            continue;
        }
        
        /* Parse the 3-byte mouse packet */
        unsigned char flags = mouse_packet[0];
        char delta_x = (char)mouse_packet[1];
        char delta_y = (char)mouse_packet[2];
        
        /* Extract button states */
        mouse_state.buttons = flags & 0x07;
        
        /* Handle X overflow */
        if (!(flags & 0x40)) {
            /* Handle X sign extension */
            int x_movement = delta_x;
            if (flags & 0x10) {
                /* Sign bit set - extend sign */
                x_movement |= 0xFFFFFF00;
            }
            mouse_state.delta_x += x_movement;
            mouse_state.x += x_movement;
        }
        
        /* Handle Y overflow */
        if (!(flags & 0x80)) {
            /* Handle Y sign extension (Y is inverted in PS/2 protocol) */
            int y_movement = -delta_y;  /* Invert Y */
            if (flags & 0x20) {
                /* Sign bit set - extend sign */
                y_movement |= 0xFFFFFF00;
            }
            mouse_state.delta_y += y_movement;
            mouse_state.y += y_movement;
        }
        
        /* Clamp mouse position to screen bounds */
        if (mouse_state.x < 0) mouse_state.x = 0;
        if (mouse_state.x >= VGA_WIDTH) mouse_state.x = VGA_WIDTH - 1;
        if (mouse_state.y < 0) mouse_state.y = 0;
        if (mouse_state.y >= VGA_HEIGHT) mouse_state.y = VGA_HEIGHT - 1;
        
        mouse_packet_ready = 0;
    }
}

void mouse_get_state(mouse_state_t *state) {
    if (state) {
        state->x = mouse_state.x;
        state->y = mouse_state.y;
        state->buttons = mouse_state.buttons;
        state->delta_x = mouse_state.delta_x;
        state->delta_y = mouse_state.delta_y;
    }
}

int mouse_is_button_pressed(int button_mask) {
    return (mouse_state.buttons & button_mask) != 0;
}

