#include "../include/uk/socket_driver.h"
#include "../include/uk/errno.h"
#include "../include/uk/assert.h"
#include "../kernel/memory.h"
#include "../kernel/string.h"

/* Maximum number of socket families */
#define MAX_SOCKET_FAMILIES 16

static struct {
	int family;
	const struct posix_socket_ops *ops;
} socket_families[MAX_SOCKET_FAMILIES];

static int num_families = 0;

int posix_socket_family_register(int family, const struct posix_socket_ops *ops) {
	if (num_families >= MAX_SOCKET_FAMILIES)
		return -ENOSPC;
	
	socket_families[num_families].family = family;
	socket_families[num_families].ops = ops;
	num_families++;
	
	return 0;
}

posix_sock *posix_socket_create(int family, int type, int protocol, struct uk_alloc *a) {
	int i;
	const struct posix_socket_ops *ops = NULL;
	posix_sock *sock;
	
	/* Find the socket family */
	for (i = 0; i < num_families; i++) {
		if (socket_families[i].family == family) {
			ops = socket_families[i].ops;
			break;
		}
	}
	
	if (!ops)
		return ERR2PTR(-EAFNOSUPPORT);
	
	/* Allocate socket structure */
	sock = (posix_sock *)kmalloc(sizeof(posix_sock));
	if (!sock)
		return ERR2PTR(-ENOMEM);
	
	memset(sock, 0, sizeof(posix_sock));
	
	/* Create socket driver */
	sock->driver = (struct posix_socket_driver *)kmalloc(sizeof(struct posix_socket_driver));
	if (!sock->driver) {
		kfree(sock);
		return ERR2PTR(-ENOMEM);
	}
	
	sock->driver->allocator = a;
	sock->driver->ops = ops;
	sock->family = family;
	sock->type = type;
	sock->protocol = protocol;
	
	/* Call the family's create function */
	if (ops->create) {
		sock->data = ops->create(sock->driver, family, type, protocol);
		if (PTRISERR(sock->data)) {
			int err = PTR2ERR(sock->data);
			kfree(sock->driver);
			kfree(sock);
			return ERR2PTR(err);
		}
	}
	
	return sock;
}

