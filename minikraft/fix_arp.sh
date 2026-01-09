#!/bin/bash
# Fix ARP issue by adding static entry or triggering ARP resolution

GUEST_IP="192.168.100.2"
TAP_NAME="tap0"

echo "=== Fixing ARP for guest connectivity ==="
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo "Error: This script must be run as root (use sudo)"
    exit 1
fi

# Method 1: Try to get MAC from QEMU console or use a known pattern
# For virtio-net-pci, QEMU generates a MAC, but we can try to discover it

echo "Attempting to resolve ARP for $GUEST_IP..."
echo ""

# First, try sending an ARP request
echo "1. Sending ARP request..."
arping -c 2 -I "$TAP_NAME" "$GUEST_IP" 2>&1 | head -10

echo ""
echo "2. Checking ARP table..."
ip neigh show dev "$TAP_NAME" | grep "$GUEST_IP"

echo ""
echo "3. If ARP still shows FAILED, we need the guest MAC address"
echo "   Check QEMU console for: 'MAC address: XX:XX:XX:XX:XX:XX'"
echo ""
echo "   Then manually add ARP entry:"
echo "   sudo ip neigh add $GUEST_IP lladdr <MAC> dev $TAP_NAME"
echo ""
echo "   Or use this script with MAC:"
echo "   sudo $0 <MAC_ADDRESS>"
echo ""

# If MAC provided as argument, add it
if [ -n "$1" ]; then
    MAC="$1"
    echo "Adding ARP entry with provided MAC: $MAC"
    ip neigh del "$GUEST_IP" dev "$TAP_NAME" 2>/dev/null
    ip neigh add "$GUEST_IP" lladdr "$MAC" dev "$TAP_NAME"
    
    echo ""
    echo "ARP entry added. Verifying..."
    ip neigh show dev "$TAP_NAME" | grep "$GUEST_IP"
    
    echo ""
    echo "Testing connectivity..."
    ping -c 1 -W 1 "$GUEST_IP" 2>&1 | head -3
fi

