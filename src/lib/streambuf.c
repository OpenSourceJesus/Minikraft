#include "../include/uk/streambuf.h"
#include "../include/uk/errno.h"
#include "../kernel/memory.h"
#include "../kernel/string.h"

struct uk_streambuf *nlbuf_alloc(struct uk_alloc *a, __sz len) {
	struct uk_streambuf *buf;
	
	(void)a;  /* We use kmalloc directly */
	
	if (len == 0)
		return NULL;
	
	buf = (struct uk_streambuf *)kmalloc(sizeof(struct uk_streambuf));
	if (!buf)
		return NULL;
	
	buf->data = (__u8 *)kmalloc(len);
	if (!buf->data) {
		kfree(buf);
		return NULL;
	}
	
	buf->len = len;
	buf->buflen = len;
	buf->allocator = a;
	
	return buf;
}

void nlbuf_free(struct uk_streambuf *buf) {
	if (!buf)
		return;
	
	if (buf->data)
		kfree(buf->data);
	kfree(buf);
}

