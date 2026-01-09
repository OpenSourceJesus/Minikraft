#!/bin/bash
# Diagnostic script to check packet flow

TAP_NAME="tap0"
GUEST_IP="192.168.100.2"

echo "=== Packet Flow Diagnostics ==="
echo ""

echo "1. Checking TAP interface status..."
ip link show $TAP_NAME 2>/dev/null | head -2
echo ""

echo "2. Checking ARP table..."
ip neigh show dev $TAP_NAME
echo ""

echo "3. Guest MAC from ARP table:"
GUEST_MAC=$(ip neigh show dev $TAP_NAME | grep "$GUEST_IP" | awk '{print $5}')
if [ -n "$GUEST_MAC" ]; then
    echo "   $GUEST_MAC"
else
    echo "   NOT FOUND - ARP resolution may have failed"
fi
echo ""

echo "4. To check if packets are reaching QEMU, run in another terminal:"
echo "   sudo tcpdump -i $TAP_NAME -e -n 'udp port 8000'"
echo "   (Look for the destination MAC address in the output)"
echo ""

echo "5. To manually send a test packet with correct MAC:"
if [ -n "$GUEST_MAC" ]; then
    echo "   sudo arping -I $TAP_NAME -c 1 $GUEST_IP"
    echo "   python3 test_udp_echo.py $GUEST_IP 8000"
else
    echo "   (Cannot determine guest MAC - check QEMU console for 'MAC address:')"
fi
echo ""

echo "6. Check QEMU console for:"
echo "   - 'MAC address: XX:XX:XX:XX:XX:XX' (should match ARP table)"
echo "   - '[RX] Packet received' (when packets arrive)"
echo "   - '[DEBUG] Polling loop iteration' (confirms loop is running)"
echo ""

