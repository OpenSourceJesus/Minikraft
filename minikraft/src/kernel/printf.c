/* Simple printf implementation for MiniKraft */

#include "../include/uk/print.h"
#include "console.h"
#include <stdarg.h>
#include <stdint.h>

static void print_uint(unsigned int value, int base) {
    char buf[32];
    int pos = 0;
    
    if (value == 0) {
        console_putchar('0');
        return;
    }
    
    while (value > 0) {
        int digit = value % base;
        buf[pos++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
        value /= base;
    }
    
    while (pos > 0) {
        console_putchar(buf[--pos]);
    }
}

void console_printf(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    
    while (*fmt) {
        if (*fmt == '%') {
            fmt++;
            switch (*fmt) {
                case 'd':
                case 'i': {
                    int val = va_arg(args, int);
                    if (val < 0) {
                        console_putchar('-');
                        val = -val;
                    }
                    print_uint((unsigned int)val, 10);
                    break;
                }
                case 'u':
                    print_uint(va_arg(args, unsigned int), 10);
                    break;
                case 'x':
                    console_puts("0x");
                    print_uint(va_arg(args, unsigned int), 16);
                    break;
                case 'p': {
                    void *ptr = va_arg(args, void *);
                    console_puts("0x");
                    print_uint((unsigned long long)(uintptr_t)ptr, 16);
                    break;
                }
                case 's': {
                    const char *str = va_arg(args, const char *);
                    if (str) {
                        console_puts(str);
                    } else {
                        console_puts("(null)");
                    }
                    break;
                }
                case 'c':
                    console_putchar(va_arg(args, int));
                    break;
                case '%':
                    console_putchar('%');
                    break;
                default:
                    console_putchar('%');
                    console_putchar(*fmt);
                    break;
            }
        } else {
            console_putchar(*fmt);
        }
        fmt++;
    }
    
    va_end(args);
}

