#ifndef __UK_PRINT_H__
#define __UK_PRINT_H__

#include <stdint.h>
#include "essentials.h"

/* Forward declaration */
void console_puts(const char *str);
void console_putchar(char c);

/* Print levels */
#define UK_LOG_NONE   0
#define UK_LOG_ERROR  1
#define UK_LOG_WARN   2
#define UK_LOG_INFO   3
#define UK_LOG_DEBUG  4

/* Simple print macros - redirect to console */
#define uk_pr_err(fmt, ...)   console_printf("[ERR] " fmt, ##__VA_ARGS__)
#define uk_pr_warn(fmt, ...)  console_printf("[WARN] " fmt, ##__VA_ARGS__)
#define uk_pr_info(fmt, ...)  console_printf("[INFO] " fmt, ##__VA_ARGS__)
#define uk_pr_debug(fmt, ...) /* Disable debug for now */

/* Format string helpers */
#define __PRIu8  "u"
#define __PRIu16 "u"
#define __PRIu32 "u"
#define __PRIu64 "llu"
#define PRIu16   "u"
#define PRIu32   "u"
#define PRIu8    "u"

/* Simple printf implementation */
extern void console_printf(const char *fmt, ...);

#endif /* __UK_PRINT_H__ */

