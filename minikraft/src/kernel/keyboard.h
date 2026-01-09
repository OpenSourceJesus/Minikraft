#ifndef KEYBOARD_H
#define KEYBOARD_H

/* Keyboard I/O ports */
#define KEYBOARD_DATA_PORT 0x60
#define KEYBOARD_STATUS_PORT 0x64

/* Key codes */
#define KEY_W 0x11
#define KEY_S 0x1F
/* Extended keys (arrow keys) have 0x80 prefix */
#define KEY_UP (0x80 | 0x48)    /* 0xE0 0x48 make, 0xE0 0xC8 break */
#define KEY_DOWN (0x80 | 0x50)   /* 0xE0 0x50 make, 0xE0 0xD0 break */
#define KEY_ESC 0x01

/* Initialize keyboard */
void keyboard_init(void);

/* Check if a key is pressed (non-blocking) */
int keyboard_is_key_pressed(unsigned char scancode);

/* Get last pressed key (returns 0 if none) */
unsigned char keyboard_get_key(void);

#endif /* KEYBOARD_H */

