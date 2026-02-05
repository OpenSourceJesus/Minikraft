#ifndef _SYS_SOCKET_H
#define _SYS_SOCKET_H

#include <stddef.h>
#include "../uk/essentials.h"

/* Socket types */
#define SOCK_STREAM    1
#define SOCK_DGRAM     2
#define SOCK_RAW       3
#define SOCK_RDM       4
#define SOCK_SEQPACKET 5
#define SOCK_NONBLOCK  04000
#define SOCK_CLOEXEC   02000000

/* Address families */
#define AF_UNSPEC      0
#define AF_UNIX        1
#define AF_INET        2
#define AF_NETLINK     16

/* Protocol families */
#define PF_UNSPEC      AF_UNSPEC
#define PF_UNIX        AF_UNIX
#define PF_INET        AF_INET
#define PF_NETLINK     AF_NETLINK

/* Socket address structure */
struct sockaddr {
	__u16 sa_family;
	char sa_data[14];
};

/* Socket length type */
typedef __u32 socklen_t;

/* Shutdown flags */
#define SHUT_RD        0
#define SHUT_WR        1
#define SHUT_RDWR      2

#endif /* _SYS_SOCKET_H */

