# Testing Minikraft Echo Server with External Packets

## Overview

The Minikraft echo server listens on **port 8080** (UDP and TCP) and echoes back any packets it receives. This guide covers the best methods to test it with external packets.

## Current Configuration

- **Echo Server Port**: `8080` (defined in `src/app/app.c` as `ECHO_PORT`)
- **Network Device**: virtio-net-pci
- **Supported Protocols**: UDP and TCP

## Method 1: TAP Networking (RECOMMENDED - Most Reliable)

TAP networking provides direct Ethernet-level access, making it the most reliable method for testing.

### Setup

1. **Create and configure TAP interface**:
   ```bash
   cd minikraft
   sudo ./setup_tap.sh
   ```
   
   This creates `tap0` with:
   - Host IP: `192.168.100.1/24`
   - Guest IP: `192.168.100.2` (configured in kernel)

2. **Build Minikraft**:
   ```bash
   python3 build.py build
   ```

3. **Run with TAP networking**:
   ```bash
   sudo python3 build.py run --network tap
   ```

### Testing from Host

**Using the test script**:
```bash
python3 test_echo_server.py 192.168.100.2 8080
```

**Using netcat (UDP)**:
```bash
echo "Hello from TAP!" | nc -u 192.168.100.2 8080
```

**Using Python**:
```python
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.sendto(b'Test packet', ('192.168.100.2', 8080))
data, addr = s.recvfrom(1024)
print(f"Echo received: {data}")
```

**Using socat**:
```bash
echo "Test message" | socat - UDP:192.168.100.2:8080
```

**Using TCP**:
```bash
echo "TCP test" | nc 192.168.100.2 8080
```

### Advantages
- ✅ Most reliable - direct Ethernet forwarding
- ✅ Full packet control
- ✅ Can use standard tools (tcpdump, wireshark)
- ✅ Bidirectional communication

### Disadvantages
- ❌ Requires root privileges
- ❌ Requires TAP interface setup

---

## Method 2: User-Mode Networking (Easier Setup)

User-mode networking is easier but less reliable for UDP packets.

### Current Issue

The `build.py` forwards port 8001→8000, but the server listens on **8080**. You need to fix the port forwarding.

### Fix Port Forwarding

Edit `minikraft/build.py` line 220 to forward the correct port:

```python
"-netdev", "user,id=mynet0,hostfwd=udp::8081-:8080,hostfwd=tcp::8081-:8080",
```

Or use the `mklinux.py` approach which forwards 8023→8023 (but server listens on 8080, so this won't work either).

### Testing

**After fixing port forwarding**:

```bash
# From host, connect to localhost:8081 (forwarded to guest:8080)
python3 test_echo_server.py 127.0.0.1 8081

# Or using netcat
echo "Test" | nc -u 127.0.0.1 8081
```

**Guest IP** (if you know it):
```bash
# Default QEMU user-mode guest IP is usually 10.0.2.15
python3 test_echo_server.py 10.0.2.15 8080
```

### Advantages
- ✅ No root required
- ✅ Easy setup
- ✅ Works for basic testing

### Disadvantages
- ❌ UDP forwarding can be unreliable
- ❌ Limited packet control
- ❌ Guest IP may vary

---

## Method 3: Raw Packet Injection (Advanced)

For advanced testing, you can inject raw packets directly into the TAP interface.

### Using scapy (Python)

```python
from scapy.all import *

# Create UDP packet
ip = IP(dst="192.168.100.2")
udp = UDP(dport=8080, sport=12345)
payload = Raw(b"Test packet")
packet = Ether() / ip / udp / payload

# Send via TAP interface
sendp(packet, iface="tap0", verbose=True)
```

### Using hping3

```bash
# UDP packet
hping3 -2 -p 8080 --data 20 192.168.100.2

# TCP SYN
hping3 -S -p 8080 192.168.100.2
```

---

## Method 4: Using tcpdump/Wireshark for Monitoring

Monitor packets to verify they're reaching the guest:

```bash
# On host, monitor TAP interface
sudo tcpdump -i tap0 -n -v 'udp port 8080 or tcp port 8080'

# Or with Wireshark
sudo wireshark -i tap0
```

---

## Quick Test Checklist

1. ✅ **TAP interface created and up** (`ip link show tap0`)
2. ✅ **Minikraft built** (`python3 build.py build`)
3. ✅ **Minikraft running with TAP** (`sudo python3 build.py run --network tap`)
4. ✅ **Server shows "Echo Server running on port 8080"** in console
5. ✅ **Test from host** (`python3 test_echo_server.py 192.168.100.2 8080`)

---

## Troubleshooting

### No Packets Received

1. **Check TAP interface**:
   ```bash
   ip link show tap0
   ip addr show tap0
   ```

2. **Check IP forwarding**:
   ```bash
   sysctl net.ipv4.ip_forward  # Should be 1
   ```

3. **Check guest is running**: Look for "Echo Server running" in QEMU console

4. **Monitor packets**:
   ```bash
   sudo tcpdump -i tap0 -n 'udp port 8080'
   ```

### Packets Not Echoed

1. **Verify port**: Server listens on **8080**, not 8000 or 8023
2. **Check protocol**: Server supports both UDP and TCP
3. **Check console output**: Look for debug messages in QEMU console
4. **Verify packet format**: Must be valid Ethernet → IP → UDP/TCP

### Permission Denied

- TAP networking requires root: use `sudo python3 build.py run --network tap`
- For user-mode, root is not required

---

## Recommended Approach

**For reliable testing with external packets, use TAP networking:**

1. Setup TAP: `sudo ./setup_tap.sh`
2. Build: `python3 build.py build`
3. Run: `sudo python3 build.py run --network tap`
4. Test: `python3 test_echo_server.py 192.168.100.2 8080`

This provides the most reliable and realistic testing environment.

---

## Port Configuration Summary

| Component | Port | Notes |
|-----------|------|-------|
| Echo Server | 8080 | Defined in `src/app/app.c` |
| TAP Guest IP | 192.168.100.2 | Configured in kernel |
| User-mode Guest IP | 10.0.2.15 | QEMU default (may vary) |
| Port Forwarding (build.py) | 8001→8000 | **Needs fix to 8001→8080** |
| Port Forwarding (mklinux.py) | 8023→8023 | **Needs fix to 8023→8080** |

**Action Required**: Update port forwarding in `build.py` and `mklinux.py` to match the actual server port (8080).
