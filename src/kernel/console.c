/* Simple console output via VGA text mode */

#include "console.h"

#define VGA_MEMORY 0xB8000
#define VGA_WIDTH 80
#define VGA_HEIGHT 25

static unsigned short *vga_buffer = (unsigned short *)VGA_MEMORY;
static int cursor_x = 0;
static int cursor_y = 0;
static int serial_available = 0;  /* Track if serial port is available */

/* I/O port functions */
static inline unsigned char inb(unsigned short port) {
    unsigned char value;
    asm volatile("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static inline void outb(unsigned short port, unsigned char value) {
    asm volatile("outb %0, %1" : : "a"(value), "Nd"(port));
}

void console_init(void) {
    /* Try to initialize serial port (COM1) - but don't hang if it fails */
    serial_available = 1;  /* Assume available, will be set to 0 if initialization fails */
    
    /* Test if serial port exists by checking if we can read the line status register */
    /* If port doesn't exist, reading will return 0xFF or cause issues */
    unsigned char test = inb(0x3F8 + 5);
    if (test == 0xFF) {
        /* Port likely doesn't exist */
        serial_available = 0;
    } else {
        /* Try to initialize */
        outb(0x3F8 + 1, 0x00);  /* Disable interrupts */
        outb(0x3F8 + 3, 0x80);  /* Enable DLAB */
        outb(0x3F8 + 0, 0x03);  /* Set baud rate divisor (low byte) */
        outb(0x3F8 + 1, 0x00);  /* Set baud rate divisor (high byte) */
        outb(0x3F8 + 3, 0x03);  /* 8 bits, no parity, one stop bit */
        outb(0x3F8 + 2, 0xC7);  /* Enable FIFO, clear, 14-byte threshold */
        outb(0x3F8 + 4, 0x0B);  /* IRQs enabled, RTS/DSR set */
    }
    
    /* Clear VGA screen */
    for (int y = 0; y < VGA_HEIGHT; y++) {
        for (int x = 0; x < VGA_WIDTH; x++) {
            const int index = y * VGA_WIDTH + x;
            vga_buffer[index] = (unsigned short)0x0F00 | ' ';
        }
    }
    cursor_x = 0;
    cursor_y = 0;
}

void console_putchar(char c) {
#ifdef ENABLE_LOGGING
if (c == '\n') {
        cursor_x = 0;
        cursor_y++;
        if (cursor_y >= VGA_HEIGHT) {
            /* Scroll */
            for (int y = 0; y < VGA_HEIGHT - 1; y++) {
                for (int x = 0; x < VGA_WIDTH; x++) {
                    vga_buffer[y * VGA_WIDTH + x] = vga_buffer[(y + 1) * VGA_WIDTH + x];
                }
            }
            /* Clear last line */
            for (int x = 0; x < VGA_WIDTH; x++) {
                vga_buffer[(VGA_HEIGHT - 1) * VGA_WIDTH + x] = (unsigned short)0x0F00 | ' ';
            }
            cursor_y = VGA_HEIGHT - 1;
        }
    } else {
        const int index = cursor_y * VGA_WIDTH + cursor_x;
        vga_buffer[index] = (unsigned short)0x0F00 | c;
        cursor_x++;
        if (cursor_x >= VGA_WIDTH) {
            cursor_x = 0;
            cursor_y++;
        }
    }
#endif
}

void console_puts(const char *str) {
#ifdef ENABLE_LOGGING
while (*str) {
        console_putchar(*str++);
    }
#endif
}

/* Also output to serial port for QEMU */
void console_putchar_serial(char c) {
#ifdef ENABLE_LOGGING
/* Skip if serial port not available */
    if (!serial_available) {
        return;
    }
    
    /* COM1 port - wait for transmitter to be ready with timeout */
    /* Use a shorter timeout to prevent long hangs, but try multiple times */
    int timeout = 5000;  /* Reduced from 10000 to fail faster */
    int attempts = 0;
    while (((inb(0x3F8 + 5) & 0x20) == 0) && (timeout-- > 0)) {
        attempts++;
        /* If we've been waiting too long, try a different approach */
        if (attempts > 1000 && (attempts % 1000 == 0)) {
            /* Check if port is still valid - if reads return 0xFF, port is gone */
            unsigned char test = inb(0x3F8 + 5);
            if (test == 0xFF) {
                serial_available = 0;
                return;
            }
        }
    }
    
    /* Only output if we didn't timeout */
    if (timeout > 0) {
        outb(0x3F8, c);
        
        /* Also handle newline */
        if (c == '\n') {
            timeout = 5000;  /* Reduced timeout */
            attempts = 0;
            while (((inb(0x3F8 + 5) & 0x20) == 0) && (timeout-- > 0)) {
                attempts++;
                if (attempts > 1000 && (attempts % 1000 == 0)) {
                    unsigned char test = inb(0x3F8 + 5);
                    if (test == 0xFF) {
                        serial_available = 0;
                        return;
                    }
                }
            }
            if (timeout > 0) {
                outb(0x3F8, '\r');
            } else {
                /* Timeout on newline - mark as unavailable */
                serial_available = 0;
            }
        }
    } else {
        /* Timeout occurred - mark serial as unavailable */
        /* But don't return immediately - try to output anyway in case port is just slow */
        /* This helps with debugging - we'd rather see garbled output than no output */
        serial_available = 0;
        /* Still try to output - might work */
        outb(0x3F8, c);
        if (c == '\n') {
            outb(0x3F8, '\r');
        }
    }
#endif
}

void console_puts_serial(const char *str) {
#ifdef ENABLE_LOGGING
while (*str) {
        console_putchar_serial(*str++);
    }
#endif
}