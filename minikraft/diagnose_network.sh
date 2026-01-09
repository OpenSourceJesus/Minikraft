#!/bin/bash
# Network diagnostic script for MiniKraft

echo "=== MiniKraft Network Diagnostics ==="
echo ""

# Check if QEMU is running
if pgrep -f "qemu-system-x86_64.*minikraft" > /dev/null; then
    echo "✓ QEMU is running"
    QEMU_RUNNING=1
else
    echo "✗ QEMU is NOT running"
    QEMU_RUNNING=0
fi
echo ""

# Check TAP interface
if ip link show tap0 &>/dev/null; then
    echo "✓ TAP interface 'tap0' exists"
    TAP_EXISTS=1
    
    # Check if it's administratively up (TAP shows NO-CARRIER until QEMU connects)
    if ip link show tap0 | grep -qE "(state UP|,UP[,>]|,UP |UP>)"; then
        echo "✓ TAP interface is administratively UP"
        if ip link show tap0 | grep -q "NO-CARRIER"; then
            echo "  (NO-CARRIER is normal - will get carrier when QEMU connects)"
        fi
        TAP_UP=1
    else
        echo "✗ TAP interface is DOWN"
        echo "  Run: sudo ip link set tap0 up"
        TAP_UP=0
    fi
    
    # Check IP configuration
    if ip addr show tap0 | grep -q "192.168.100.1"; then
        echo "✓ TAP has IP 192.168.100.1"
    else
        echo "⚠ TAP IP not configured (expected 192.168.100.1)"
    fi
else
    echo "✗ TAP interface 'tap0' does NOT exist"
    TAP_EXISTS=0
    TAP_UP=0
fi
echo ""

# Check port 8001 (user-mode)
if netstat -tuln 2>/dev/null | grep -q ":8001" || ss -tuln 2>/dev/null | grep -q ":8001"; then
    echo "⚠ Port 8001 is in use (may conflict with user-mode forwarding)"
else
    echo "✓ Port 8001 is free"
fi
echo ""

# Check port 8000
if netstat -tuln 2>/dev/null | grep -q ":8000" || ss -tuln 2>/dev/null | grep -q ":8000"; then
    echo "⚠ Port 8000 is in use"
    netstat -tuln 2>/dev/null | grep ":8000" || ss -tuln 2>/dev/null | grep ":8000"
else
    echo "✓ Port 8000 is free"
fi
echo ""

# Recommendations
echo "=== Recommendations ==="
if [ $QEMU_RUNNING -eq 0 ]; then
    echo "1. Start MiniKraft: python3 build.py run"
fi

if [ $TAP_EXISTS -eq 0 ]; then
    echo "2. For TAP networking, run: sudo ./setup_tap.sh"
    echo "   Then use: python3 build.py run --network tap"
fi

if [ $TAP_EXISTS -eq 1 ] && [ $TAP_UP -eq 0 ]; then
    echo "2. Bring TAP interface up: sudo ip link set tap0 up"
fi

echo ""
echo "=== Testing ==="
echo "To test user-mode networking:"
echo "  python3 test_udp_echo.py 127.0.0.1 8001"
echo ""
echo "To test TAP networking:"
echo "  python3 test_udp_echo.py 192.168.100.2 8000"
echo ""
echo "Check MiniKraft console for:"
echo "  [RX] *** PACKET RECEIVED *** - packets are arriving"
echo "  [STATUS] Still polling... - device is working but no packets"

