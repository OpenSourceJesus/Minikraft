#!/bin/bash
# Comprehensive diagnostic for packet flow issues

GUEST_IP="192.168.100.2"
TAP_NAME="tap0"

echo "=== Packet Flow Diagnostic ==="
echo ""

# Check QEMU
echo "1. Checking QEMU..."
if pgrep -f "qemu.*tap" > /dev/null; then
    echo "   ✓ QEMU is running with TAP networking"
    QEMU_PID=$(pgrep -f "qemu.*tap" | head -1)
    echo "   QEMU PID: $QEMU_PID"
else
    echo "   ✗ QEMU is NOT running"
    echo "   Start with: sudo python3 build.py run --network tap"
    exit 1
fi

# Check TAP interface
echo ""
echo "2. Checking TAP interface..."
if ip link show "$TAP_NAME" | grep -qE "<.*LOWER_UP.*>"; then
    echo "   ✓ TAP interface has carrier (QEMU connected)"
else
    echo "   ✗ TAP interface has NO-CARRIER (QEMU not connected)"
    exit 1
fi

# Check ARP
echo ""
echo "3. Checking ARP table..."
ARP_STATUS=$(ip neigh show dev "$TAP_NAME" | grep "$GUEST_IP" | awk '{print $4}')
if [ "$ARP_STATUS" = "FAILED" ] || [ -z "$ARP_STATUS" ]; then
    echo "   ✗ ARP entry is FAILED or missing"
    echo "   This means the host doesn't know the guest's MAC address"
    echo ""
    echo "   Solution: Get MAC from QEMU console and add ARP entry:"
    echo "   Look in QEMU console for: 'MAC address: XX:XX:XX:XX:XX:XX'"
    echo "   Then run: sudo ip neigh add $GUEST_IP lladdr <MAC> dev $TAP_NAME"
    echo ""
    echo "   Or try: sudo ./fix_arp.sh"
else
    echo "   ✓ ARP entry exists: $ARP_STATUS"
fi

# Check routing
echo ""
echo "4. Checking routing..."
ROUTE=$(ip route get "$GUEST_IP" 2>/dev/null)
if echo "$ROUTE" | grep -q "$TAP_NAME"; then
    echo "   ✓ Route to $GUEST_IP via $TAP_NAME"
else
    echo "   ✗ Route to $GUEST_IP not via $TAP_NAME"
    echo "   Route: $ROUTE"
fi

# Test packet send
echo ""
echo "5. Testing packet send..."
echo "   Sending test packet (this will fail if ARP is broken)..."
timeout 1 nc -u -w 1 "$GUEST_IP" 8000 <<< "test" 2>&1 | head -3

# Instructions
echo ""
echo "=== Next Steps ==="
echo ""
echo "If ARP is FAILED:"
echo "  1. Check QEMU console for 'MAC address: XX:XX:XX:XX:XX:XX'"
echo "  2. Run: sudo ip neigh add $GUEST_IP lladdr <MAC> dev $TAP_NAME"
echo "  3. Test again: echo 'test' | nc -u $GUEST_IP 8000"
echo ""
echo "To monitor packets:"
echo "  Terminal 1: sudo tcpdump -i $TAP_NAME -n -v 'udp port 8000'"
echo "  Terminal 2: echo 'test' | nc -u $GUEST_IP 8000"
echo ""
echo "If packets still don't appear in tcpdump:"
echo "  - Check QEMU console for 'Device status set to DRIVER_OK'"
echo "  - Check QEMU console for 'RX queue' messages"
echo "  - Verify guest is receiving packets (check QEMU console logs)"

