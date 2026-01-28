/* Simple printf implementation for MiniKraft */

#include "../include/uk/print.h"
#include "console.h"
#include <stdarg.h>
#include <stdint.h>

static void print_uint(unsigned int value, int base) {
    char buf[32];
    int pos = 0;
    
    if (value == 0) {
#ifdef ENABLE_LOGGING
        console_putchar('0');
#endif
        return;
    }
    
    while (value > 0) {
        int digit = value % base;
        buf[pos++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
        value /= base;
    }
    
    while (pos > 0) {
#ifdef ENABLE_LOGGING
        console_putchar(buf[--pos]);
#endif
    }
}

/* Helper to print formatted string to both VGA and serial */
static void print_formatted(const char *fmt, va_list args, int to_serial) {
    while (*fmt) {
        if (*fmt == '%') {
            fmt++;
            switch (*fmt) {
                case 'd':
                case 'i': {
                    int val = va_arg(args, int);
                    if (val < 0) {
                        if (to_serial) {
#ifdef ENABLE_LOGGING
                            console_putchar_serial('-');
#endif
                        } else {
#ifdef ENABLE_LOGGING
                            console_putchar('-');
#endif
                        }
                        val = -val;
                    }
                    if (to_serial) {
                        char buf[32];
                        int pos = 0;
                        if (val == 0) {
#ifdef ENABLE_LOGGING
                            console_putchar_serial('0');
#endif
                        } else {
                            while (val > 0) {
                                buf[pos++] = '0' + (val % 10);
                                val /= 10;
                            }
                            while (pos > 0) {
#ifdef ENABLE_LOGGING
                                console_putchar_serial(buf[--pos]);
#endif
                            }
                        }
                    } else {
                        print_uint((unsigned int)val, 10);
                    }
                    break;
                }
                case 'u': {
                    unsigned int val = va_arg(args, unsigned int);
                    if (to_serial) {
                        char buf[32];
                        int pos = 0;
                        if (val == 0) {
#ifdef ENABLE_LOGGING
                            console_putchar_serial('0');
#endif
                        } else {
                            while (val > 0) {
                                buf[pos++] = '0' + (val % 10);
                                val /= 10;
                            }
                            while (pos > 0) {
#ifdef ENABLE_LOGGING
                                console_putchar_serial(buf[--pos]);
#endif
                            }
                        }
                    } else {
                        print_uint(val, 10);
                    }
                    break;
                }
                case 'x': {
                    unsigned int val = va_arg(args, unsigned int);
                    if (to_serial) {
#ifdef ENABLE_LOGGING
                        console_putchar_serial('0');
#endif
#ifdef ENABLE_LOGGING
                        console_putchar_serial('x');
#endif
                        char buf[32];
                        int pos = 0;
                        if (val == 0) {
#ifdef ENABLE_LOGGING
                            console_putchar_serial('0');
#endif
                        } else {
                            while (val > 0) {
                                int digit = val % 16;
                                buf[pos++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
                                val /= 16;
                            }
                            while (pos > 0) {
#ifdef ENABLE_LOGGING
                                console_putchar_serial(buf[--pos]);
#endif
                            }
                        }
                    } else {
#ifdef ENABLE_LOGGING
                        console_puts("0x");
#endif
                        print_uint(val, 16);
                    }
                    break;
                }
                case 'p': {
                    void *ptr = va_arg(args, void *);
                    uintptr_t val = (uintptr_t)ptr;
                    if (to_serial) {
#ifdef ENABLE_LOGGING
                        console_putchar_serial('0');
#endif
#ifdef ENABLE_LOGGING
                        console_putchar_serial('x');
#endif
                        char buf[32];
                        int pos = 0;
                        if (val == 0) {
#ifdef ENABLE_LOGGING
                            console_putchar_serial('0');
#endif
                        } else {
                            while (val > 0) {
                                int digit = val % 16;
                                buf[pos++] = (digit < 10) ? ('0' + digit) : ('a' + digit - 10);
                                val /= 16;
                            }
                            while (pos > 0) {
#ifdef ENABLE_LOGGING
                                console_putchar_serial(buf[--pos]);
#endif
                            }
                        }
                    } else {
#ifdef ENABLE_LOGGING
                        console_puts("0x");
#endif
                        print_uint((unsigned long long)val, 16);
                    }
                    break;
                }
                case 's': {
                    const char *str = va_arg(args, const char *);
                    if (str) {
                        if (to_serial) {
#ifdef ENABLE_LOGGING
                            console_puts_serial(str);
#endif
                        } else {
#ifdef ENABLE_LOGGING
                            console_puts(str);
#endif
                        }
                    } else {
                        if (to_serial) {
#ifdef ENABLE_LOGGING
                            console_puts_serial("(null)");
#endif
                        } else {
#ifdef ENABLE_LOGGING
                            console_puts("(null)");
#endif
                        }
                    }
                    break;
                }
                case 'c': {
                    char c = va_arg(args, int);
                    if (to_serial) {
#ifdef ENABLE_LOGGING
                        console_putchar_serial(c);
#endif
                    } else {
#ifdef ENABLE_LOGGING
                        console_putchar(c);
#endif
                    }
                    break;
                }
                case '%':
                    if (to_serial) {
#ifdef ENABLE_LOGGING
                        console_putchar_serial('%');
#endif
                    } else {
#ifdef ENABLE_LOGGING
                        console_putchar('%');
#endif
                    }
                    break;
                default:
                    if (to_serial) {
#ifdef ENABLE_LOGGING
                        console_putchar_serial('%');
#endif
#ifdef ENABLE_LOGGING
                        console_putchar_serial(*fmt);
#endif
                    } else {
#ifdef ENABLE_LOGGING
                        console_putchar('%');
#endif
#ifdef ENABLE_LOGGING
                        console_putchar(*fmt);
#endif
                    }
                    break;
            }
        } else {
            if (to_serial) {
#ifdef ENABLE_LOGGING
                console_putchar_serial(*fmt);
#endif
            } else {
#ifdef ENABLE_LOGGING
                console_putchar(*fmt);
#endif
            }
        }
        fmt++;
    }
}

#ifdef ENABLE_LOGGING
void console_printf(const char *fmt, ...) {
    // va_list args_vga, args_serial;
    // va_start(args_vga, fmt);
    // va_start(args_serial, fmt);
    
    // /* Print to both VGA and serial using separate va_lists */
    // print_formatted(fmt, args_vga, 0);  /* VGA */
    // print_formatted(fmt, args_serial, 1);  /* Serial */
    
    // va_end(args_vga);
    // va_end(args_serial);
    (void)fmt;
}
#endif

