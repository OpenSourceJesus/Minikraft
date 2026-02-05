#ifndef __UK_MBOX_H__
#define __UK_MBOX_H__

#include "essentials.h"
#include <stddef.h>

struct uk_alloc;

/* Simple mailbox structure */
struct uk_mbox {
	void **messages;
	__u32 capacity;
	__u32 head;
	__u32 tail;
	__u32 count;
};

/* Create a mailbox */
struct uk_mbox *uk_mbox_create(struct uk_alloc *a, __u32 capacity);

/* Free a mailbox */
void uk_mbox_free(struct uk_alloc *a, struct uk_mbox *mbox);

/* Try to receive a message (non-blocking) */
int uk_mbox_recv_try(struct uk_mbox *mbox, void **msg);

/* Send a message (non-blocking) */
int uk_mbox_send_try(struct uk_mbox *mbox, void *msg);

#endif /* __UK_MBOX_H__ */

