#ifndef __UK_NETLINK_DRIVER_H__
#define __UK_NETLINK_DRIVER_H__

#include "../essentials.h"
#include "../socket_driver.h"
#include <stdint.h>

struct uk_alloc;
struct uk_streambuf;

/* Netlink message header (Linux-compatible) */
struct nlmsghdr {
	__u32 nlmsg_len;   /* Length of message including header */
	__u16 nlmsg_type;   /* Message type */
	__u16 nlmsg_flags;  /* Additional flags */
	__u32 nlmsg_seq;   /* Sequence number */
	__u32 nlmsg_pid;   /* PID of the process sending the message */
};

/* Netlink address structure */
struct sockaddr_nl {
	__u16 nl_family;  /* AF_NETLINK */
	__u16 nl_pad;     /* Zero */
	__u32 nl_pid;     /* Port ID */
	__u32 nl_groups;  /* Multicast groups mask */
};

/* Netlink context */
struct nl_ctx {
	struct uk_alloc *allocator;
	const struct posix_netlink_protocol *drv;
	__u32 nl_pid;
	__u32 nl_groups;
	__u8 flags;
	void *nl_recvqueue;  /* Mailbox for received messages */
};

/* Netlink protocol operations */
struct posix_netlink_protocol_ops {
	int (*create)(struct nl_ctx *ctx);
	void (*close)(struct nl_ctx *ctx);
	int (*handle)(struct nl_ctx *ctx, const struct nlmsghdr *nlh);
};

/* Netlink protocol driver */
struct posix_netlink_protocol {
	int protocol;
	const char *libname;
	const struct posix_netlink_protocol_ops *ops;
};

/* Netlink message macros */
#define NLMSG_ALIGN(len) (((len) + 3) & ~3)
#define NLMSG_HDRLEN ((__u32)sizeof(struct nlmsghdr))
#define NLMSG_LENGTH(len) ((len) + NLMSG_HDRLEN)
#define NLMSG_SPACE(len) NLMSG_ALIGN(NLMSG_LENGTH(len))
#define NLMSG_DATA(nlh) ((void *)(((char *)(nlh)) + NLMSG_HDRLEN))
#define NLMSG_NEXT(nlh, len) \
	((len) -= NLMSG_ALIGN((nlh)->nlmsg_len), \
	 (struct nlmsghdr *)(((char *)(nlh)) + NLMSG_ALIGN((nlh)->nlmsg_len)))
#define NLMSG_OK(nlh, len) \
	((len) >= (__u32)NLMSG_HDRLEN && \
	 (nlh)->nlmsg_len >= NLMSG_HDRLEN && \
	 (nlh)->nlmsg_len <= (len))
#define NLMSG_PAYLOAD(nlh, len) ((nlh)->nlmsg_len - NLMSG_ALIGN(len))

/* Netlink protocol registration */
extern int posix_netlink_protocol_register(struct posix_netlink_protocol *proto);

#define POSIX_NETLINK_PROTOCOL_REGISTER(protocol, libname, ops) \
	static struct posix_netlink_protocol \
	__posix_netlink_protocol_##protocol = { \
		.protocol = protocol, \
		.libname = libname, \
		.ops = ops \
	}; \
	static void __attribute__((constructor)) \
	__posix_netlink_protocol_register_##protocol(void) { \
		posix_netlink_protocol_register(&__posix_netlink_protocol_##protocol); \
	}

/* Helper to get netlink context PID */
static inline __u32 nl_ctx_pid(struct nl_ctx *ctx) {
	return ctx ? ctx->nl_pid : 0;
}

/* Netlink address family */
#define AF_NETLINK 16

/* Netlink protocol numbers */
#define NETLINK_ROUTE 0
#define NETLINK_UNUSED 1
#define NETLINK_USERSOCK 2
#define NETLINK_FIREWALL 3
#define NETLINK_SOCK_DIAG 4
#define NETLINK_NFLOG 5
#define NETLINK_XFRM 6
#define NETLINK_SELINUX 7
#define NETLINK_ISCSI 8
#define NETLINK_AUDIT 9
#define NETLINK_FIB_LOOKUP 10
#define NETLINK_CONNECTOR 11
#define NETLINK_NETFILTER 12
#define NETLINK_IP6_FW 13
#define NETLINK_DNRTMSG 14
#define NETLINK_KOBJECT_UEVENT 15
#define NETLINK_GENERIC 16

#endif /* __UK_NETLINK_DRIVER_H__ */

