# QEMU Echo Server Test

This directory contains a test setup where a C echo server runs in QEMU and a Python client runs on the host to test it.

## Files

- `test_qemu_echo.py` - Main test script that builds the server, runs QEMU, and tests it
- `echo_client.py` - Standalone Python client for manual testing
- `echo_server.c` - C UDP echo server (runs in QEMU)
- `qemu_init_echo.c` - Helper init program for QEMU (optional)

## Quick Start

### Automated Test

Run the complete automated test:

```bash
python3 test_qemu_echo.py
```

This will:
1. Build the echo server statically
2. Create a minimal rootfs with the server
3. Start QEMU with the server
4. Run Python client tests
5. Clean up

### Options

```bash
# Use a different port
python3 test_qemu_echo.py --port 8080

# Send more test packets
python3 test_qemu_echo.py --packets 10

# Disable KVM acceleration
python3 test_qemu_echo.py --no-kvm

# Verbose output
python3 test_qemu_echo.py --verbose

# Specify custom kernel
python3 test_qemu_echo.py --kernel ./linux/arch/x86_64/boot/bzImage
```

### Manual Testing

If you want to test manually:

1. **Start QEMU with echo server** (using `mklinux.py` or manually):
   ```bash
   # Using mklinux.py approach
   python3 mklinux.py --run
   ```

2. **Run Python client** (in another terminal):
   ```bash
   # Single message
   python3 echo_client.py 127.0.0.1 8000 "Hello, QEMU!"

   # Interactive mode
   python3 echo_client.py 127.0.0.1 8000 --interactive

   # Multiple packets
   python3 echo_client.py 127.0.0.1 8000 "Test" --packets 5
   ```

## How It Works

1. **QEMU Networking**: QEMU uses user networking with port forwarding:
   - Host port 8000 → Guest port 8000
   - The guest IP is typically `10.0.2.15`
   - The host connects to `127.0.0.1:8000` which is forwarded to the guest

2. **Echo Server**: The C server binds to `0.0.0.0:8000` in the guest to accept connections from the host

3. **Python Client**: Connects to `127.0.0.1:8000` on the host, which QEMU forwards to the guest

## Requirements

- QEMU (`qemu-system-x86_64`)
- Linux kernel built (default: `./linux/arch/x86_64/boot/bzImage`)
- GCC for building the echo server
- Python 3

## Troubleshooting

### QEMU fails to start:
- Check that the kernel exists at the specified path
- Verify QEMU is installed: `qemu-system-x86_64 --version`
- Try disabling KVM: `--no-kvm`

### No response from server:
- Wait a few seconds after QEMU starts for the server to initialize
- Check that the port is correct (default: 8000)
- Verify QEMU networking is configured correctly
- Try increasing timeout: `--timeout 5.0`

### Build errors:
- Ensure GCC is installed
- Check that `echo_server.c` exists
- Verify static linking works: `gcc --version`

## Architecture

```
┌─────────────────┐         ┌──────────────┐         ┌─────────────────┐
│  Python Client  │────────▶│  QEMU Host   │────────▶│  C Echo Server  │
│  (Terminal)     │         │  Port Forward│         │  (QEMU Guest)   │
│  127.0.0.1:8000 │         │  8000→8000    │         │  0.0.0.0:8000   │
└─────────────────┘         └──────────────┘         └─────────────────┘
```

The Python client runs on the host and connects to `127.0.0.1:8000`, which QEMU forwards to the guest where the C echo server is listening.

