#!/bin/bash
# Verify TAP interface connection to QEMU

TAP_NAME="tap0"
GUEST_IP="192.168.100.2"

echo "=== Verifying TAP Interface Connection ==="
echo ""

# Check if TAP exists
if ! ip link show "$TAP_NAME" &>/dev/null; then
    echo "✗ TAP interface $TAP_NAME does not exist"
    echo "  Run: sudo ./setup_tap.sh"
    exit 1
fi

echo "✓ TAP interface $TAP_NAME exists"

# Check if TAP is up
# TAP interfaces show "UP" in angle brackets when administratively up
# They may show "state DOWN" when NO-CARRIER (QEMU not connected), which is normal
# Pattern: look for UP in the angle brackets (e.g., <NO-CARRIER,BROADCAST,MULTICAST,UP>)
if ip link show "$TAP_NAME" | grep -qE "<.*UP.*>"; then
    echo "✓ TAP interface is administratively UP"
else
    echo "✗ TAP interface is DOWN"
    echo "  Run: sudo ip link set $TAP_NAME up"
    exit 1
fi

# Check carrier status
# NO-CARRIER is normal when QEMU is not running - it's not an error
if ip link show "$TAP_NAME" | grep -q "NO-CARRIER"; then
    echo "⚠ TAP interface shows NO-CARRIER (this is normal if QEMU is not running)"
    echo "  When QEMU starts with TAP networking, the carrier will appear"
    echo "  QEMU must be running with: -netdev tap,id=mynet0,ifname=$TAP_NAME"
    echo ""
    echo "  Check if QEMU is running:"
    echo "    ps aux | grep qemu"
    echo ""
    echo "  If QEMU is running, check its network arguments:"
    echo "    ps aux | grep qemu | grep -o 'netdev.*'"
    echo ""
    echo "  Note: NO-CARRIER is OK - packets can still be sent, but QEMU must be running"
else
    echo "✓ TAP interface has carrier (QEMU is connected)"
fi

# Check IP configuration
if ip addr show "$TAP_NAME" | grep -q "192.168.100.1"; then
    echo "✓ TAP interface has IP 192.168.100.1"
else
    echo "⚠ TAP interface IP not configured (expected 192.168.100.1)"
    echo "  Run: sudo ip addr add 192.168.100.1/24 dev $TAP_NAME"
fi

# Check routing
if ip route | grep -q "192.168.100.0/24.*$TAP_NAME"; then
    echo "✓ Route to 192.168.100.0/24 via $TAP_NAME exists"
else
    echo "⚠ Route to 192.168.100.0/24 not found"
    echo "  This might be okay if using default routing"
fi

# Test packet capture
echo ""
echo "=== Testing Packet Capture ==="
echo "To test if packets reach tap0, run in another terminal:"
echo "  sudo tcpdump -i $TAP_NAME -n -v 'udp port 8000'"
echo ""
echo "Then send a test packet:"
echo "  echo 'test' | nc -u 192.168.100.2 8000"
echo ""
echo "If tcpdump shows nothing, packets aren't reaching tap0."
echo "This could mean:"
echo "  1. Packets are being sent to the wrong interface"
echo "  2. Routing is misconfigured"
echo "  3. Firewall is blocking packets"
echo "  4. QEMU virtio device isn't in DRIVER_OK state"

