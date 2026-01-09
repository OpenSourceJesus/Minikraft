# Testing MiniKraft Echo Server with External UDP Packets

This guide explains how to test MiniKraft's UDP echo server with external packets from your host machine or network.

## Quick Start

**Recommended Method (TAP Networking):**

```bash
# 1. Setup TAP interface
cd minikraft
sudo ./setup_tap.sh

# 2. Build MiniKraft
python3 build.py build

# 3. Run with TAP networking
sudo python3 build.py run --network tap

# 4. In another terminal, test the server
python3 test_udp_echo.py 192.168.100.2 8080
```

## Server Configuration

- **Echo Server Port**: `8080` (UDP and TCP)
- **Guest IP (TAP)**: `192.168.100.2`
- **Host IP (TAP)**: `192.168.100.1`
- **Network Device**: virtio-net-pci

## Method 1: TAP Networking (RECOMMENDED)

TAP networking provides direct Ethernet-level access, making it the most reliable method for testing external packets.

### Setup Steps

1. **Create TAP interface:**
   ```bash
   cd minikraft
   sudo ./setup_tap.sh
   ```

2. **Build MiniKraft:**
   ```bash
   python3 build.py build
   ```

3. **Run with TAP networking:**
   ```bash
   sudo python3 build.py run --network tap
   ```

   You should see in the console:
   ```
   UDP/TCP Echo Server running on port 8080
   Waiting for UDP and TCP packets...
   ```

### Testing Methods

#### Using the Test Script (Easiest)

```bash
# Basic test (5 packets)
python3 test_udp_echo.py 192.168.100.2 8080

# Custom test (10 packets, 0.5s interval)
python3 test_udp_echo.py 192.168.100.2 8080 --count 10 --interval 0.5
```

#### Using netcat

```bash
# Send a single UDP packet
echo "Hello from TAP!" | nc -u 192.168.100.2 8080

# Send and wait for response (with timeout)
echo "Test message" | nc -u -w 2 192.168.100.2 8080
```

#### Using Python (One-liner)

```bash
python3 -c "
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.sendto(b'Hello from TAP!', ('192.168.100.2', 8080))
data, addr = s.recvfrom(1024)
print('Echo received:', data.decode())
"
```

#### Using socat

```bash
echo "Test message" | socat - UDP:192.168.100.2:8080
```

#### Using hping3 (Advanced)

```bash
# Send UDP packet with custom payload
hping3 -2 -p 8080 --data 20 192.168.100.2

# Send with custom message
echo -n "Custom message" | hping3 -2 -p 8080 --data 20 --file - 192.168.100.2
```

### Advantages

- ✅ Most reliable - direct Ethernet forwarding
- ✅ Full packet control
- ✅ Can use standard tools (tcpdump, wireshark)
- ✅ Bidirectional communication
- ✅ Works with external machines on your network

### Disadvantages

- ❌ Requires root privileges
- ❌ Requires TAP interface setup

---

## Method 2: User-Mode Networking (Easier Setup)

User-mode networking is easier but **less reliable for UDP packets** due to QEMU's NAT limitations.

### Setup Steps

1. **Build MiniKraft:**
   ```bash
   python3 build.py build
   ```

2. **Run with user-mode networking (default):**
   ```bash
   python3 build.py run
   ```

   **Note**: You need to configure port forwarding in `build.py` to forward host port → guest port 8080.

### Testing

If port forwarding is configured (e.g., host:8081 → guest:8080):

```bash
# Test via forwarded port
python3 test_udp_echo.py 127.0.0.1 8081

# Or using netcat
echo "Test" | nc -u 127.0.0.1 8081
```

### Advantages

- ✅ No root required
- ✅ Easy setup
- ✅ Works for basic testing

### Disadvantages

- ❌ UDP forwarding can be unreliable
- ❌ Limited packet control
- ❌ Guest IP may vary (usually 10.0.2.15)
- ❌ External network access is limited

---

## Method 3: Monitoring Packets

Monitor packets to verify they're reaching the guest:

### Using tcpdump

```bash
# On host, monitor TAP interface
sudo tcpdump -i tap0 -n -v 'udp port 8080 or tcp port 8080'

# More detailed output
sudo tcpdump -i tap0 -n -X 'udp port 8080'
```

### Using Wireshark

```bash
# Start Wireshark on TAP interface
sudo wireshark -i tap0

# Filter: udp.port == 8080
```

---

## Troubleshooting

### No Packets Received

1. **Check TAP interface:**
   ```bash
   ip link show tap0
   ip addr show tap0
   ```

2. **Check IP forwarding:**
   ```bash
   sysctl net.ipv4.ip_forward  # Should be 1
   ```

3. **Check guest is running:**
   - Look for "Echo Server running on port 8080" in QEMU console
   - Verify network device initialization messages

4. **Monitor packets:**
   ```bash
   sudo tcpdump -i tap0 -n 'udp port 8080'
   ```

### Packets Not Echoed

1. **Verify port**: Server listens on **8080**, not 8000
2. **Check protocol**: Server supports both UDP and TCP
3. **Check console output**: Look for debug messages in QEMU console
4. **Verify packet format**: Must be valid Ethernet → IP → UDP

### Permission Denied

- TAP networking requires root: use `sudo python3 build.py run --network tap`
- For user-mode, root is not required

### Connection Timeout

1. **Verify TAP interface is up:**
   ```bash
   ip link show tap0 | grep "state UP"
   ```

2. **Check firewall rules:**
   ```bash
   sudo iptables -L -n -v | grep tap0
   ```

3. **Test connectivity:**
   ```bash
   # Try pinging (may not work, but worth trying)
   ping -c 1 192.168.100.2
   ```

---

## Quick Test Checklist

1. ✅ **TAP interface created and up** (`ip link show tap0`)
2. ✅ **MiniKraft built** (`python3 build.py build`)
3. ✅ **MiniKraft running with TAP** (`sudo python3 build.py run --network tap`)
4. ✅ **Server shows "Echo Server running on port 8080"** in console
5. ✅ **Test from host** (`python3 test_udp_echo.py 192.168.100.2 8080`)

---

## Network Configuration Summary

| Component | Value |
|-----------|-------|
| Echo Server Port | `8080` (UDP and TCP) |
| TAP Interface | `tap0` |
| Host IP (TAP) | `192.168.100.1/24` |
| Guest IP (TAP) | `192.168.100.2` |
| User-mode Guest IP | `10.0.2.15` (QEMU default, may vary) |

---

## Advanced Testing

### Testing from Another Machine

If you want to test from another machine on your network:

1. **Configure routing on host:**
   ```bash
   # On host machine, enable IP forwarding
   sudo sysctl -w net.ipv4.ip_forward=1
   
   # Add route on external machine (if needed)
   sudo ip route add 192.168.100.0/24 via <host-ip>
   ```

2. **Test from external machine:**
   ```bash
   python3 test_udp_echo.py 192.168.100.2 8080
   ```

### Using Raw Sockets (Advanced)

For advanced packet crafting:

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

---

## Recommended Approach

**For reliable testing with external UDP packets, use TAP networking:**

1. Setup TAP: `sudo ./setup_tap.sh`
2. Build: `python3 build.py build`
3. Run: `sudo python3 build.py run --network tap`
4. Test: `python3 test_udp_echo.py 192.168.100.2 8080`

This provides the most reliable and realistic testing environment.
