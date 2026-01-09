#ifndef __UK_ERRPTR_H__
#define __UK_ERRPTR_H__

#include "essentials.h"

#define ERR2PTR(err) ((void *)(intptr_t)(err))
#define PTR2ERR(ptr) ((int)(intptr_t)(ptr))
#define PTRISERR(ptr) ((intptr_t)(ptr) < 0)

#endif /* __UK_ERRPTR_H__ */

