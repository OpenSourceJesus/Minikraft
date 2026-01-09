# Testing MiniKraft UDP Echo Server with TAP Networking

This guide explains how to test MiniKraft's UDP echo server using TAP networking, which provides reliable packet forwarding compared to QEMU's user-mode networking.

## Overview

- **Guest IP**: `192.168.100.2` (MiniKraft)
- **Host IP**: `192.168.100.1` (TAP interface)
- **UDP Port**: `8000` (echo server listens on this port)
- **Network**: TAP interface (`tap0`)

## Step 1: Set Up TAP Interface

First, create and configure the TAP interface:

```bash
cd minikraft
sudo ./setup_tap.sh
```

This script will:
- Create a TAP interface named `tap0`
- Configure host IP as `192.168.100.1/24`
- Bring the interface up
- Enable IP forwarding

**Manual setup** (if script doesn't work):

```bash
# Create TAP interface
sudo ip tuntap add mode tap name tap0

# Configure IP address
sudo ip addr add 192.168.100.1/24 dev tap0

# Bring interface up
sudo ip link set tap0 up

# Enable IP forwarding
sudo sysctl -w net.ipv4.ip_forward=1
```

## Step 2: Build MiniKraft

Build the kernel with the echo server:

```bash
cd minikraft
python3 build.py build
```

## Step 3: Run MiniKraft with TAP Networking

Run MiniKraft with TAP networking enabled:

```bash
sudo python3 build.py run --network tap
```

**Note**: TAP networking requires root privileges because it needs access to the TAP interface.

The guest will automatically get IP `192.168.100.2` (configured in the kernel code).

## Step 4: Test UDP Echo Server

### Method 1: Using the Test Script

From the host machine (in a new terminal):

```bash
cd minikraft
python3 test_udp_echo.py 192.168.100.2 8000
```

This will:
- Send 5 UDP packets to the guest at `192.168.100.2:8000`
- Wait for echoes
- Report success/failure

### Method 2: Using netcat

```bash
# Send a test packet
echo "Hello UDP Echo Server!" | nc -u 192.168.100.2 8000

# Or send and wait for response
echo "Test message" | nc -u -w 2 192.168.100.2 8000
```

### Method 3: Using Python

```bash
python3 -c "
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.sendto(b'Hello from TAP!', ('192.168.100.2', 8000))
data, addr = s.recvfrom(1024)
print('Echo received:', data.decode())
"
```

### Method 4: Using socat

```bash
echo "Test message" | socat - UDP:192.168.100.2:8000
```

## Expected Output

### In MiniKraft Console

You should see:

```
========================================
MiniKraft UDP Echo Server
========================================

Found network device: virtio-net
MAC address: 02:00:00:00:00:01
MTU: 1500

UDP Echo Server running on port 8000
Waiting for UDP packets...

Echoed UDP packet #1 (XX bytes)
Echoed UDP packet #2 (XX bytes)
...
```

### In Test Script Output

```
============================================================
MiniKraft UDP Echo Server Test
============================================================
Target: 192.168.100.2:8000
Sending 5 test packets...

[1/5] Sending: Hello Echo Server! Test packet #1
        ✓ Echo received: Hello Echo Server! Test packet #1
[2/5] Sending: Hello Echo Server! Test packet #2
        ✓ Echo received: Hello Echo Server! Test packet #2
...
============================================================
Results: 5/5 packets echoed successfully
============================================================
✓ All tests passed!
```

## Troubleshooting

### 1. TAP Interface Not Found

**Error**: `TAP interface 'tap0' does not exist`

**Solution**:
```bash
sudo ./setup_tap.sh
# Or manually:
sudo ip tuntap add mode tap name tap0
sudo ip addr add 192.168.100.1/24 dev tap0
sudo ip link set tap0 up
```

### 2. Cannot Connect to Guest

**Error**: `Connection refused` or timeout

**Check**:
- Is MiniKraft running? Check QEMU console
- Is TAP interface up? `ip link show tap0`
- Is guest IP correct? Should be `192.168.100.2`
- Is IP forwarding enabled? `sysctl net.ipv4.ip_forward` (should be 1)

**Solution**:
```bash
# Check TAP status
ip link show tap0
ip addr show tap0

# Re-enable IP forwarding
sudo sysctl -w net.ipv4.ip_forward=1

# Verify guest is reachable (ping may not work, but try)
ping -c 1 192.168.100.2
```

### 3. No Packets Received in Guest

**Check**:
- Is the echo server running? Look for "UDP Echo Server running on port 8000" in console
- Are packets being sent? Check with `tcpdump` on host:
  ```bash
  sudo tcpdump -i tap0 -n udp port 8000
  ```
- Is the network device initialized? Check for "Found network device" message

### 4. Packets Not Echoed

**Check**:
- Is the packet UDP? The server only processes UDP packets
- Is destination port 8000? The server only echoes packets to port 8000
- Check MiniKraft console for error messages
- Verify packet format (Ethernet → IP → UDP)

### 5. Permission Denied

**Error**: `Permission denied` when running QEMU

**Solution**: TAP networking requires root. Use `sudo`:
```bash
sudo python3 build.py run --network tap
```

### 6. TAP Interface Shows NO-CARRIER

This is **normal** until QEMU connects to the TAP interface. Once QEMU starts with `--network tap`, the interface will show as UP with carrier.

## Network Configuration Summary

| Component | Value |
|-----------|-------|
| TAP Interface | `tap0` |
| Host IP | `192.168.100.1/24` |
| Guest IP | `192.168.100.2` |
| UDP Port | `8000` |
| Network Type | TAP (requires root) |

## Cleanup

To remove the TAP interface when done:

```bash
sudo ip link set tap0 down
sudo ip tuntap del mode tap name tap0
```

Or use the cleanup script (if available):
```bash
sudo ./cleanup_tap.sh
```

## Advantages of TAP Networking

1. **Reliable**: Direct Ethernet packet forwarding, no NAT issues
2. **Full Control**: Can use standard networking tools (tcpdump, wireshark)
3. **Realistic**: Closer to real network conditions
4. **Bidirectional**: Both host and guest can initiate connections

## Comparison: TAP vs User-Mode Networking

| Feature | TAP | User-Mode |
|---------|-----|-----------|
| Reliability | Excellent | Unreliable for UDP |
| Requires Root | Yes | No |
| Setup Complexity | Medium | Low |
| Packet Control | Full | Limited |
| Guest IP | Configurable (192.168.100.2) | Fixed (10.0.2.15) |
| Host Access | Direct | Via port forwarding |

For UDP echo server testing, **TAP networking is recommended** for reliable results.

