# Unikraft UDP Echo Server

A Unikraft application that implements a UDP echo server with networking support using lwIP.

## Features

- UDP echo server on port 8015
- Networking support via lwIP library
- Echoes back all received UDP packets

## Building

### Using kraft (recommended)

```bash
cd unikraft-echo-server
kraft build
```

### Using make (traditional)

```bash
cd unikraft-echo-server
make
```

## Running

### Using kraft

```bash
kraft run --network bridge:br0 --ip 192.168.100.2
```

### Using QEMU directly

```bash
qemu-system-x86_64 -kernel build/echo-server_qemu-x86_64 -nographic -netdev tap,id=net0,ifname=tap0,script=no,downscript=no -device virtio-net-pci,netdev=net0
```

## Testing

Use the test script:

```bash
sudo python3 mklinux.py --run --tap --unikraft --app-path ./unikraft-echo-server @test_echo_server.c
```

Or test manually:

```bash
echo "Hello, Unikraft!" | nc -u 192.168.100.2 8015
```

## Configuration

The echo server listens on port 8015 by default. To change the port, edit `main.c` and modify the `ECHO_PORT` constant.
