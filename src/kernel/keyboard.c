/* Simple keyboard input handler */

#include "keyboard.h"

static unsigned char last_key = 0;
static unsigned char key_states[256] = {0};

/* I/O port functions */
static inline unsigned char inb(unsigned short port) {
    unsigned char value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outb(unsigned short port, unsigned char value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

void keyboard_init(void) {
    /* Enable keyboard interrupts (simplified - in real implementation would use PIC) */
    /* For polling, we just need to be able to read the data port */
    last_key = 0;
}

/* Process all pending keys in the keyboard buffer */
static void keyboard_process_buffer(void) {
    static unsigned char expecting_e0 = 0;
    
    /* Process all available keys in the buffer */
    while (inb(KEYBOARD_STATUS_PORT) & 0x01) {
        unsigned char key = inb(KEYBOARD_DATA_PORT);
        
        /* Check for extended key prefix (0xE0) */
        if (key == 0xE0) {
            expecting_e0 = 1;
            continue;
        }
        
        /* Handle key press (bit 7 clear) and release (bit 7 set) */
        if (key & 0x80) {
            /* Key released */
            unsigned char scancode = key & 0x7F;
            if (expecting_e0) {
                /* Extended key release - store with 0x80 prefix */
                key_states[0x80 | scancode] = 0;
            } else {
                key_states[scancode] = 0;
            }
            expecting_e0 = 0;
        } else {
            /* Key pressed */
            if (expecting_e0) {
                /* Extended key press - store with 0x80 prefix */
                unsigned char ext_scancode = 0x80 | key;
                key_states[ext_scancode] = 1;
                last_key = ext_scancode;
            } else {
                key_states[key] = 1;
                last_key = key;
            }
            expecting_e0 = 0;
        }
    }
}

int keyboard_is_key_pressed(unsigned char scancode) {
    /* Process all pending keys first */
    keyboard_process_buffer();
    
    /* Return the state of the requested key */
    return key_states[scancode];
}

unsigned char keyboard_get_key(void) {
    unsigned char key = last_key;
    last_key = 0;  /* Clear after reading */
    return key;
}

