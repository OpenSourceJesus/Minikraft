#!/bin/bash
# Setup ARP entry for guest IP
# This is needed because the guest may not respond to ARP requests immediately

GUEST_IP="192.168.100.2"
TAP_NAME="tap0"

echo "=== Setting up ARP entry for guest ==="
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo "Error: This script must be run as root (use sudo)"
    exit 1
fi

# Get the MAC address of the TAP interface
TAP_MAC=$(ip link show "$TAP_NAME" | grep -oE "link/ether [0-9a-f:]+" | cut -d' ' -f2)

if [ -z "$TAP_MAC" ]; then
    echo "Error: Could not get MAC address from TAP interface"
    exit 1
fi

echo "TAP interface MAC: $TAP_MAC"
echo "Guest IP: $GUEST_IP"
echo ""

# For virtio-net, QEMU typically uses a MAC address based on the TAP interface
# But we need to get the actual guest MAC from QEMU console output
# For now, let's try using the TAP MAC or a derived one

echo "Note: The guest MAC address should be shown in QEMU console output"
echo "Look for: 'MAC address: XX:XX:XX:XX:XX:XX'"
echo ""
echo "To manually add ARP entry with a specific MAC:"
echo "  sudo ip neigh add $GUEST_IP lladdr <GUEST_MAC> dev $TAP_NAME"
echo ""
echo "Or to use the TAP MAC (may not work if guest uses different MAC):"
read -p "Try using TAP MAC? (y/n) " -n 1 -r
echo
if [[ $REPLY =~ ^[Yy]$ ]]; then
    echo "Adding ARP entry with TAP MAC..."
    ip neigh del "$GUEST_IP" dev "$TAP_NAME" 2>/dev/null
    ip neigh add "$GUEST_IP" lladdr "$TAP_MAC" dev "$TAP_NAME"
    
    echo ""
    echo "ARP entry added. Checking..."
    ip neigh show dev "$TAP_NAME" | grep "$GUEST_IP"
    
    echo ""
    echo "Testing connectivity..."
    ping -c 1 -W 1 "$GUEST_IP" 2>&1 | head -3
fi

