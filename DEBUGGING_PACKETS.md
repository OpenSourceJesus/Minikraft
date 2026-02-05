# Debugging Packet Reception Issues

## Problem
Packets sent from host to guest via QEMU hostfwd are not being received by MiniKraft.

## Current Setup
- Host port: 8001
- Guest port: 8000
- QEMU command: `hostfwd=udp::8001-:8000`
- Network device: virtio-net-pci

## Debugging Steps

### 1. Verify QEMU is Running with Correct Options
Check the QEMU command line includes:
```
-netdev user,id=mynet0,hostfwd=udp::8001-:8000
-device virtio-net-pci,netdev=mynet0
```

### 2. Check if Packets are Being Sent
From host:
```bash
# Test sending a packet
python3 test_port_forward.py 8001

# Or use netcat
echo "test" | nc -u 127.0.0.1 8001
```

### 3. Check MiniKraft Console Output
Look for:
- `[INFO] Entering main receive loop` - confirms loop is running
- `[RX] *** PACKET RECEIVED ***` - confirms packets are arriving
- `[DEBUG] First 32 bytes (hex):` - shows packet contents
- `[DEBUG] Ethernet type: 0x...` - shows packet type

### 4. Possible Issues

#### Issue A: No `[RX] *** PACKET RECEIVED ***` messages
**Symptom**: Packets are not reaching the guest at all.

**Possible causes**:
1. QEMU hostfwd not working with raw Ethernet packets
2. Network device not properly initialized
3. Receive queue not configured correctly
4. QEMU user-mode networking limitation

**Solutions to try**:
- Verify network device initialization messages show success
- Check if ARP packets are received (would confirm device works)
- Try TAP networking instead of user-mode
- Verify QEMU version supports UDP hostfwd

#### Issue B: Packets received but not echoed
**Symptom**: See `[RX] *** PACKET RECEIVED ***` but no echo.

**Check**:
- Ethernet type (should be 0x800 for IP)
- IP protocol (should be 17 for UDP)
- UDP destination port (should be 8000)
- IP destination address (should match guest IP or be broadcast)

### 5. QEMU User-Mode Networking Limitations

QEMU's user-mode networking (SLIRP) has known limitations:
- May not forward all UDP packets correctly
- Works better with full IP stack (not raw Ethernet)
- Some UDP behaviors may not work as expected

### 6. Alternative: Test with TAP Networking

If user-mode networking doesn't work, try TAP:
```bash
# Requires root
sudo ip tuntap add mode tap name tap0
sudo ip addr add 192.168.100.1/24 dev tap0
sudo ip link set tap0 up

# QEMU command (add to build.py):
-netdev tap,id=mynet0,ifname=tap0,script=no,downscript=no
-device virtio-net-pci,netdev=mynet0
```

Then configure guest IP to 192.168.100.2 and test from host.

### 7. Verify Network Device Status

Check MiniKraft console for:
- `[DEBUG] Network device started successfully`
- `[DEBUG] RX queue configured successfully`
- `[DEBUG] TX queue configured successfully`
- MAC address and MTU displayed correctly

### 8. Test Packet Reception

The code now logs:
- All received packets (any type)
- Packet hex dump (first 32 bytes)
- Ethernet type analysis
- ARP packet detection

If you see ARP packets but no IP packets, the device is working but hostfwd might not be forwarding UDP correctly.

## Next Steps

1. Rebuild MiniKraft with latest debug code
2. Run MiniKraft and watch console
3. Send test packets from host
4. Check console output to see where packets are being lost
5. Share console output for further diagnosis

