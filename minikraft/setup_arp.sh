#!/bin/bash
# Helper script to set up static ARP entry for MiniKraft guest
# This is a workaround if ARP isn't working properly

TAP_NAME="tap0"
GUEST_IP="192.168.100.2"

echo "Setting up static ARP entry for MiniKraft guest..."
echo "TAP interface: $TAP_NAME"
echo "Guest IP: $GUEST_IP"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo "Error: This script must be run as root (use sudo)"
    exit 1
fi

# Get the MAC address from the TAP interface
# Note: This is the host-side MAC. The guest MAC will be different.
# We need to get it from QEMU or the guest console output.
TAP_MAC=$(ip link show $TAP_NAME | grep -oE "link/ether [0-9a-f:]+" | cut -d' ' -f2)

if [ -z "$TAP_MAC" ]; then
    echo "Error: Could not get MAC address from TAP interface"
    exit 1
fi

echo "TAP interface MAC: $TAP_MAC"
echo ""
echo "To set up ARP entry, you need the guest's MAC address."
echo "Check the QEMU console output for 'MAC address: XX:XX:XX:XX:XX:XX'"
echo ""
echo "Then run:"
echo "  sudo arp -i $TAP_NAME -s $GUEST_IP <GUEST_MAC>"
echo ""
echo "Or to add it manually:"
echo "  sudo ip neigh add $GUEST_IP lladdr <GUEST_MAC> dev $TAP_NAME"

