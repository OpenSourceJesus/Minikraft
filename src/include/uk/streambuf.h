#ifndef __UK_STREAMBUF_H__
#define __UK_STREAMBUF_H__

#include "essentials.h"
#include <stddef.h>

struct uk_alloc;

/* Simple streambuf structure */
struct uk_streambuf {
	__u8 *data;
	__sz len;
	__sz buflen;
	struct uk_alloc *allocator;
};

/* Create a streambuf */
struct uk_streambuf *nlbuf_alloc(struct uk_alloc *a, __sz len);

/* Free a streambuf */
void nlbuf_free(struct uk_streambuf *buf);

/* Get streambuf data pointer */
static inline void *nlbuf_data(struct uk_streambuf *buf) {
	return buf ? buf->data : NULL;
}

/* Get streambuf length */
static inline __sz nlbuf_len(struct uk_streambuf *buf) {
	return buf ? buf->len : 0;
}

#endif /* __UK_STREAMBUF_H__ */

