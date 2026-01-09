#include "../include/uk/mbox.h"
#include "../include/uk/errno.h"
#include "../kernel/memory.h"
#include "../kernel/string.h"

struct uk_mbox *uk_mbox_create(struct uk_alloc *a, __u32 capacity) {
	struct uk_mbox *mbox;
	
	(void)a;  /* We use kmalloc directly */
	
	if (capacity == 0)
		return NULL;
	
	mbox = (struct uk_mbox *)kmalloc(sizeof(struct uk_mbox));
	if (!mbox)
		return NULL;
	
	mbox->messages = (void **)kmalloc(sizeof(void *) * capacity);
	if (!mbox->messages) {
		kfree(mbox);
		return NULL;
	}
	
	mbox->capacity = capacity;
	mbox->head = 0;
	mbox->tail = 0;
	mbox->count = 0;
	
	return mbox;
}

void uk_mbox_free(struct uk_alloc *a, struct uk_mbox *mbox) {
	(void)a;
	
	if (!mbox)
		return;
	
	if (mbox->messages)
		kfree(mbox->messages);
	kfree(mbox);
}

int uk_mbox_recv_try(struct uk_mbox *mbox, void **msg) {
	if (!mbox || !msg)
		return -EINVAL;
	
	if (mbox->count == 0)
		return -1;  /* No messages available */
	
	*msg = mbox->messages[mbox->head];
	mbox->head = (mbox->head + 1) % mbox->capacity;
	mbox->count--;
	
	return 0;
}

int uk_mbox_send_try(struct uk_mbox *mbox, void *msg) {
	if (!mbox || !msg)
		return -EINVAL;
	
	if (mbox->count >= mbox->capacity)
		return -ENOSPC;  /* Mailbox full */
	
	mbox->messages[mbox->tail] = msg;
	mbox->tail = (mbox->tail + 1) % mbox->capacity;
	mbox->count++;
	
	return 0;
}

