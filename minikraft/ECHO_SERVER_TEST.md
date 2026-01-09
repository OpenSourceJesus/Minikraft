# UDP Echo Server Test Guide

## Overview

The MiniKraft UDP Echo Server listens on port 7 (echo port) and echoes back any UDP packets it receives. It works at the IP stack level, parsing Ethernet, IP, and UDP headers.

## Building

The echo server is built as part of the MiniKraft kernel:

```bash
cd minikraft
python3 build.py build
```

## Running

Start MiniKraft in QEMU:

```bash
python3 build.py run
```

The echo server will:
1. Initialize the network device
2. Display the MAC address and MTU
3. Start listening for UDP packets on port 7
4. Print a message for each packet it echoes

## Testing

### Method 1: Using the Python Test Script

From the host machine, run the test script:

```bash
cd minikraft
python3 test_udp_echo.py
```

This will:
- Send 5 UDP packets to the guest (default IP: 10.0.2.15)
- Wait for echoes
- Report success/failure

You can specify a custom IP and port:
```bash
python3 test_udp_echo.py 10.0.2.15 7
```

### Method 2: Using netcat or similar tools

From the host machine:

```bash
# Send a test packet
echo "Hello Echo Server!" | nc -u 10.0.2.15 7

# Or using Python
python3 -c "import socket; s=socket.socket(socket.AF_INET, socket.SOCK_DGRAM); s.sendto(b'Hello', ('10.0.2.15', 7)); data, addr = s.recvfrom(1024); print('Echo:', data)"
```

### Method 3: Using socat

```bash
echo "Test message" | socat - UDP:10.0.2.15:7
```

## Expected Output

### In MiniKraft Console

```
========================================
MiniKraft UDP Echo Server
========================================

Found network device: virtio-net
MAC address: 02:00:00:00:00:01
MTU: 1500

UDP Echo Server running on port 7
Waiting for UDP packets...

Echoed UDP packet #1 (18 bytes)
Echoed UDP packet #2 (18 bytes)
...
```

### In Test Script Output

```
============================================================
MiniKraft UDP Echo Server Test
============================================================
Target: 10.0.2.15:7
Sending 5 test packets...

[1/5] Sending: Hello Echo Server! Test packet #1
        ✓ Echo received: Hello Echo Server! Test packet #1
[2/5] Sending: Hello Echo Server! Test packet #2
        ✓ Echo received: Hello Echo Server! Test packet #2
...
```

## Troubleshooting

1. **No packets received**: 
   - Verify QEMU networking is enabled
   - Check that the guest IP is correct (default: 10.0.2.15 for user-mode networking)
   - Check firewall settings on the host

2. **Packets not echoed**:
   - Check MiniKraft console for error messages
   - Verify the packet is UDP and destined for port 7
   - Check that the network device initialized successfully

3. **Build errors**:
   - Ensure all dependencies are installed
   - Check that the build completed successfully

## Implementation Details

The echo server:
- Receives packets via the netdev interface
- Parses Ethernet headers to identify IP packets
- Parses IP headers to identify UDP packets
- Parses UDP headers to check destination port (7)
- Swaps source/destination MAC addresses
- Swaps source/destination IP addresses
- Swaps source/destination UDP ports
- Recalculates IP checksum
- Sends the echoed packet back

## Notes

- The echo server only processes UDP packets destined for port 7
- Other packets are silently ignored
- The implementation uses a simple polling loop (no interrupts)
- Checksums are recalculated for IP headers
- UDP checksums are set to 0 (simplified implementation)

