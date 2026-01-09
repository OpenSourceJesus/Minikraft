#!/bin/bash
# Quick fix script to bring TAP interface up

TAP_NAME="tap0"

if [ "$EUID" -ne 0 ]; then 
    echo "Error: This script must be run as root (use sudo)"
    exit 1
fi

echo "Bringing TAP interface $TAP_NAME up..."
ip link set "$TAP_NAME" up

# Check if interface is administratively up (TAP interfaces show NO-CARRIER until QEMU connects)
if ip link show "$TAP_NAME" | grep -qE "(state UP|,UP,|,UP )"; then
    echo "✓ TAP interface is administratively UP"
    echo ""
    echo "Note: TAP interface will show NO-CARRIER until QEMU connects to it."
    echo "This is normal and the interface will work once QEMU starts."
    echo ""
    echo "You can now run MiniKraft with TAP networking:"
    echo "  sudo python3 build.py run --network tap"
    
    # Show current status
    echo ""
    echo "Current TAP interface status:"
    ip link show "$TAP_NAME" | grep -E "(tap0|state|mtu)"
else
    echo "✗ Failed to bring TAP interface up"
    echo ""
    echo "Current status:"
    ip link show "$TAP_NAME" 2>&1 || echo "Interface not found"
    exit 1
fi

