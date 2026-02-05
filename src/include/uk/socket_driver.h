#ifndef __UK_SOCKET_DRIVER_H__
#define __UK_SOCKET_DRIVER_H__

#include "essentials.h"
#include "errno.h"
#include <stddef.h>

struct uk_alloc;

/* Forward declarations */
typedef struct posix_sock posix_sock;
typedef struct posix_socket_driver posix_socket_driver;

/* Socket operations structure */
struct posix_socket_ops {
	void *(*create)(struct posix_socket_driver *drv, int family, int type, int protocol);
	int (*accept4)(posix_sock *s, void *addr, __u32 *addr_len, int flags);
	int (*bind)(posix_sock *s, const void *addr, __u32 addr_len);
	int (*shutdown)(posix_sock *s, int how);
	int (*getpeername)(posix_sock *s, void *restrict addr, __u32 *restrict addr_len);
	int (*getsockname)(posix_sock *s, void *restrict addr, __u32 *restrict addr_len);
	int (*getsockopt)(posix_sock *s, int lvl, int opt, void *optval, __u32 *optlen);
	int (*setsockopt)(posix_sock *s, int lvl, int opt, const void *val, __u32 optlen);
	int (*connect)(posix_sock *s, const void *addr, __u32 addr_len);
	int (*listen)(posix_sock *s, int backlog);
	__ssz (*recvfrom)(posix_sock *s, void *buf, __sz len, int flags,
			  void *from, __u32 *fromlen);
	__ssz (*recvmsg)(posix_sock *s, struct msghdr *msg, int flags);
	__ssz (*sendmsg)(posix_sock *s, const struct msghdr *msg, int flags);
	__ssz (*sendto)(posix_sock *s, const void *buf, __sz len, int flags,
			const void *dest_addr, __u32 addrlen);
	int (*socketpair)(struct posix_socket_driver *d, int family, int type,
			  int prot, void *usockvec[2]);
	int (*close)(posix_sock *s);
	int (*ioctl)(posix_sock *s, int request, void *argp);
	void (*poll_setup)(posix_sock *s);
};

/* Socket structure */
struct posix_sock {
	struct posix_socket_driver *driver;
	void *data;  /* Driver-specific data */
	int family;
	int type;
	int protocol;
};

/* Socket driver structure */
struct posix_socket_driver {
	struct uk_alloc *allocator;
	const struct posix_socket_ops *ops;
};

/* msghdr structure */
struct msghdr {
	void *msg_name;
	__u32 msg_namelen;
	struct iovec *msg_iov;
	int msg_iovlen;
	void *msg_control;
	__u32 msg_controllen;
	int msg_flags;
};

/* iovec structure */
struct iovec {
	void *iov_base;
	__sz iov_len;
};

/* Socket family registration */
#define POSIX_SOCKET_FAMILY_REGISTER(family, ops) \
	static void __attribute__((constructor)) \
	__posix_socket_family_register_##family(void) { \
		extern int posix_socket_family_register(int, const struct posix_socket_ops *); \
		posix_socket_family_register(family, ops); \
	}

/* Helper to get socket data */
static inline void *posix_sock_get_data(posix_sock *s) {
	return s ? s->data : NULL;
}

/* Socket family registration function */
int posix_socket_family_register(int family, const struct posix_socket_ops *ops);

/* Socket creation */
posix_sock *posix_socket_create(int family, int type, int protocol, struct uk_alloc *a);

#endif /* __UK_SOCKET_DRIVER_H__ */

