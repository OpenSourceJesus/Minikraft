# IP Stack Integration for MiniKraft

This document describes the IP stack and netlink socket support that has been added to MiniKraft.

## Overview

The IP stack implementation includes:

1. **Socket Driver Infrastructure** - POSIX-compatible socket API framework
2. **Netlink Socket Support** - Linux-compatible netlink socket implementation
3. **Supporting Infrastructure**:
   - Mailbox system for message queuing
   - Streambuf utilities for message handling
   - I/O vector utilities for scatter/gather operations

## Architecture

### Socket Driver Layer

The socket driver layer (`src/lib/socket_driver.c`) provides:
- Socket family registration system
- Socket creation and management
- Generic socket operations framework

### Netlink Socket Implementation

The netlink socket implementation (`src/lib/netlink_socket.c`) provides:
- AF_NETLINK socket family support
- Netlink message handling
- Protocol driver registration system

### Supporting Components

- **Mailbox** (`src/lib/mbox.c`): Simple message queue for netlink messages
- **Streambuf** (`src/lib/streambuf.c`): Buffer management for netlink messages
- **IOV Utilities** (`src/include/uk/file/iovutil.h`): Scatter/gather operations

## Files Added

### Headers
- `src/include/uk/socket_driver.h` - Socket driver API
- `src/include/uk/netlink/driver.h` - Netlink protocol definitions
- `src/include/uk/mbox.h` - Mailbox API
- `src/include/uk/streambuf.h` - Streambuf API
- `src/include/uk/file/iovutil.h` - I/O vector utilities
- `src/include/sys/socket.h` - POSIX socket constants

### Implementation
- `src/lib/socket_driver.c` - Socket driver implementation
- `src/lib/netlink_socket.c` - Netlink socket implementation
- `src/lib/mbox.c` - Mailbox implementation
- `src/lib/streambuf.c` - Streambuf implementation

## Usage

### Creating a Netlink Socket

```c
#include "../include/uk/socket_driver.h"
#include "../include/sys/socket.h"
#include "../include/uk/netlink/driver.h"

struct uk_alloc *a = /* your allocator */;
posix_sock *sock = posix_socket_create(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE, a);
if (PTRISERR(sock)) {
    int err = PTR2ERR(sock);
    /* Handle error */
}
```

### Registering a Netlink Protocol Handler

```c
#include "../include/uk/netlink/driver.h"

static int my_protocol_handle(struct nl_ctx *ctx, const struct nlmsghdr *nlh) {
    /* Handle netlink message */
    return 0;
}

static int my_protocol_create(struct nl_ctx *ctx) {
    /* Initialize protocol */
    return 0;
}

static void my_protocol_close(struct nl_ctx *ctx) {
    /* Cleanup */
}

static const struct posix_netlink_protocol_ops my_ops = {
    .create = my_protocol_create,
    .close = my_protocol_close,
    .handle = my_protocol_handle,
};

POSIX_NETLINK_PROTOCOL_REGISTER(NETLINK_ROUTE, "my-protocol", &my_ops);
```

### Sending Netlink Messages

```c
struct nlmsghdr *nlh;
struct sockaddr_nl addr = {
    .nl_family = AF_NETLINK,
    .nl_pad = 0,
    .nl_pid = 0,  /* Kernel */
    .nl_groups = 0
};

/* Build netlink message */
nlh = /* ... */;

/* Send message */
ssize_t sent = sock->driver->ops->sendto(sock, nlh, nlh->nlmsg_len, 0,
                                         &addr, sizeof(addr));
```

### Receiving Netlink Messages

```c
struct nlmsghdr *nlh;
char buf[4096];
struct sockaddr_nl from;
socklen_t fromlen = sizeof(from);

ssize_t received = sock->driver->ops->recvfrom(sock, buf, sizeof(buf), 0,
                                                &from, &fromlen);
if (received > 0) {
    nlh = (struct nlmsghdr *)buf;
    /* Process message */
}
```

## Integration

The netlink socket family is automatically registered during kernel initialization in `src/kernel/kernel.c`:

```c
extern void netlink_socket_register_family(void);
netlink_socket_register_family();
```

## Protocol Support

Currently, the netlink infrastructure supports:
- **NETLINK_ROUTE** (0) - Routing/netlink messages
- **NETLINK_GENERIC** (16) - Generic netlink

Additional protocols can be registered using `POSIX_NETLINK_PROTOCOL_REGISTER`.

## Limitations

1. **No Process Management**: PID handling is simplified (always returns 1)
2. **No Multicast**: Only unicast user-to-kernel communication is supported
3. **No Polling**: Poll/select support is stubbed
4. **Simple Memory Management**: Uses kmalloc/kfree (no real free support yet)

## Future Enhancements

- Full IP stack (IPv4/IPv6)
- TCP/UDP transport layers
- Full POSIX socket API
- Process ID management
- Multicast group support
- Polling/select support

## Notes

- The implementation is adapted from Unikraft's netlink socket driver
- Constructors don't work in freestanding mode, so explicit registration functions are used
- The mailbox system uses a simple circular buffer
- Streambuf is a simple wrapper around kmalloc'd buffers

