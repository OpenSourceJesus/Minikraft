# TCP Connection Hang Fix

## The Problem

TCP connections were hanging because **the TCP checksum was set to 0**, causing network stacks to drop the packets as invalid.

## The Fix

I've updated `minikraft/src/app/app.c` to calculate proper TCP checksums. The TCP checksum includes:
- Pseudo-header (source IP, destination IP, protocol, TCP length)
- TCP header
- TCP data/payload

## Next Steps

1. **Rebuild MiniKraft** to include the fix:
   ```bash
   cd /home/gileadcosman/pythonlinux/minikraft
   python3 build.py
   ```

2. **Restart QEMU** with the new image:
   ```bash
   cd "/home/gileadcosman/pythonlinux/Echo Server"
   python3 EchoServer.py
   ```

3. **Test TCP**:
   ```bash
   echo "Hello TCP" | nc 127.0.0.1 12345
   ```

## Testing UDP (Which Should Already Work)

UDP should work without rebuilding. Test with:

```bash
# Option 1: Using nc with UDP
echo "Hello UDP" | nc -u -w 2 127.0.0.1 12345

# Option 2: Using Python
python3 -c "
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.sendto(b'Hello UDP!', ('127.0.0.1', 12345))
data, addr = s.recvfrom(1024)
print('Received:', data.decode())
"

# Option 3: Using the test script
./test_udp.sh
```

## Why UDP Might Work But TCP Doesn't

UDP is simpler - it doesn't require connection establishment, sequence numbers, or complex state management. The UDP checksum in MiniKraft might already be calculated correctly, or UDP packets might work even with a zero checksum in some configurations.

TCP requires:
- Three-way handshake (SYN, SYN-ACK, ACK)
- Sequence number tracking
- Proper checksums
- Connection state management

The simplified TCP implementation in MiniKraft handles the handshake, but the missing checksum was causing packets to be dropped.
