#!/bin/bash
# Setup TAP networking for QEMU MiniKraft

TAP_NAME="tap0"
TAP_IP="192.168.100.1"
GUEST_IP="192.168.100.2"
NETMASK="24"

echo "Setting up TAP networking for MiniKraft..."
echo "TAP interface: $TAP_NAME"
echo "Host IP: $TAP_IP/$NETMASK"
echo "Guest IP: $GUEST_IP"
echo ""

# Check if running as root
if [ "$EUID" -ne 0 ]; then 
    echo "Error: This script must be run as root (use sudo)"
    exit 1
fi

# Check if TAP already exists
if ip link show "$TAP_NAME" &>/dev/null; then
    echo "TAP interface $TAP_NAME already exists"
    read -p "Remove and recreate? (y/n) " -n 1 -r
    echo
    if [[ $REPLY =~ ^[Yy]$ ]]; then
        echo "Removing existing TAP interface..."
        ip link set "$TAP_NAME" down 2>/dev/null
        ip tuntap del mode tap name "$TAP_NAME" 2>/dev/null
    else
        echo "Keeping existing interface"
        exit 0
    fi
fi

# Create TAP interface
echo "Creating TAP interface..."
ip tuntap add mode tap name "$TAP_NAME"

# Configure IP address
echo "Configuring IP address..."
ip addr add "$TAP_IP/$NETMASK" dev "$TAP_NAME"

# Bring interface up
echo "Bringing interface up..."
ip link set "$TAP_NAME" up

# Verify it's up
if ip link show "$TAP_NAME" | grep -q "state UP"; then
    echo "✓ TAP interface is UP"
else
    echo "✗ WARNING: TAP interface may not be UP"
    echo "  Try: sudo ip link set $TAP_NAME up"
fi

# Enable IP forwarding
echo "Enabling IP forwarding..."
sysctl -w net.ipv4.ip_forward=1 > /dev/null

# Show status
echo ""
echo "TAP interface configured:"
ip addr show "$TAP_NAME"
echo ""
echo "To test from host:"
echo "  python3 test_udp_echo.py $GUEST_IP 8080"
echo ""
echo "To remove TAP interface:"
echo "  sudo ip link set $TAP_NAME down"
echo "  sudo ip tuntap del mode tap name $TAP_NAME"

