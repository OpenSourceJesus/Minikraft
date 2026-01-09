#ifndef __UK_ESSENTIALS_H__
#define __UK_ESSENTIALS_H__

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/* ssize_t is not in freestanding mode, define it */
#ifndef _SSIZE_T_DEFINED
#define _SSIZE_T_DEFINED
typedef long ssize_t;
#endif

/* Type definitions */
typedef uint8_t  __u8;
typedef uint16_t __u16;
typedef uint32_t __u32;
typedef uint64_t __u64;
typedef int8_t   __s8;
typedef int16_t __s16;
typedef int32_t __s32;
typedef int64_t __s64;

typedef size_t __sz;
typedef ssize_t __ssz;

/* Alignment macros */
#define ALIGN_UP(x, a)   (((x) + (a) - 1) & ~((a) - 1))
#define ALIGN_DOWN(x, a) ((x) & ~((a) - 1))

/* Power of 2 check */
#define POWER_OF_2(x) (((x) != 0) && (((x) & ((x) - 1)) == 0))

/* Min/Max */
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

/* Container of */
#define __containerof(ptr, type, member) \
    ((type *)((char *)(ptr) - __offsetof(type, member)))

#define __offsetof(type, member) \
    ((__sz) &((type *)0)->member)

/* Unused attribute */
#define __maybe_unused __attribute__((unused))
#define __unused __attribute__((unused))

/* Branch prediction hints */
#define likely(x)   __builtin_expect(!!(x), 1)
#define unlikely(x) __builtin_expect(!!(x), 0)

/* Error handling */
#define ERR2PTR(err) ((void *)(intptr_t)(err))
#define PTR2ERR(ptr) ((int)(intptr_t)(ptr))
#define PTRISERR(ptr) ((intptr_t)(ptr) < 0)

/* Stringify */
#define __XSTRINGIFY(x) #x
#define __STRINGIFY(x) __XSTRINGIFY(x)

#endif /* __UK_ESSENTIALS_H__ */

