#ifndef __UK_ASSERT_H__
#define __UK_ASSERT_H__

#include "essentials.h"

/* Forward declaration */
void console_puts(const char *str);

/* Simple assertion - halt on failure */
#define UK_ASSERT(cond) \
    do { \
        if (!(cond)) { \
            console_puts("[ASSERT FAIL] " __STRINGIFY(cond) "\n"); \
            for(;;) asm volatile("hlt"); \
        } \
    } while(0)

#endif /* __UK_ASSERT_H__ */

