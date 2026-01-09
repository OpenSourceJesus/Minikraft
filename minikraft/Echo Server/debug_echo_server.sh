#!/bin/bash

echo "=== Echo Server Debugging Script ==="
echo ""

# Check if QEMU is running
echo "1. Checking for running QEMU instances..."
QEMU_COUNT=$(ps aux | grep -E "qemu-system" | grep -v grep | wc -l)
if [ $QEMU_COUNT -eq 0 ]; then
    echo "   ❌ No QEMU instances found"
    echo "   → Run EchoServer.py first to start QEMU"
    exit 1
else
    echo "   ✓ Found $QEMU_COUNT QEMU instance(s)"
    ps aux | grep -E "qemu-system" | grep -v grep | head -1
fi

echo ""

# Check port forwarding
echo "2. Checking port forwarding..."
echo "   Checking port 12345 (EchoServer.py default):"
if netstat -tln 2>/dev/null | grep -q ":12345 " || ss -tln 2>/dev/null | grep -q ":12345 "; then
    echo "   ✓ Port 12345 is listening"
    PORT_12345=$(netstat -tlnp 2>/dev/null | grep ":12345 " || ss -tlnp 2>/dev/null | grep ":12345 ")
    echo "   $PORT_12345"
else
    echo "   ❌ Port 12345 is NOT listening"
fi

echo "   Checking port 8001 (alternative):"
if netstat -tln 2>/dev/null | grep -q ":8001 " || ss -tln 2>/dev/null | grep -q ":8001 "; then
    echo "   ✓ Port 8001 is listening"
    PORT_8001=$(netstat -tlnp 2>/dev/null | grep ":8001 " || ss -tlnp 2>/dev/null | grep ":8001 ")
    echo "   $PORT_8001"
else
    echo "   ❌ Port 8001 is NOT listening"
fi

echo ""

# Test connections
echo "3. Testing connections..."
echo "   Testing port 12345:"
timeout 2 bash -c "echo 'TEST' | nc -w 1 127.0.0.1 12345 2>&1" && echo "   ✓ Connection successful" || echo "   ❌ Connection failed or no response"

echo "   Testing port 8001:"
timeout 2 bash -c "echo 'TEST' | nc -w 1 127.0.0.1 8001 2>&1" && echo "   ✓ Connection successful" || echo "   ❌ Connection failed or no response"

echo ""

# Check if server_bin exists
echo "4. Checking if server binary exists..."
if [ -f "./server_bin" ]; then
    echo "   ✓ server_bin found"
    ls -lh ./server_bin
else
    echo "   ❌ server_bin not found"
    echo "   → Run EchoServer.py to compile it"
fi

echo ""

# Check if client_bin exists
echo "5. Checking if client binary exists..."
if [ -f "./client_bin" ]; then
    echo "   ✓ client_bin found"
    ls -lh ./client_bin
else
    echo "   ❌ client_bin not found"
    echo "   → Run EchoServer.py to compile it"
fi

echo ""
echo "=== Troubleshooting Steps ==="
echo ""
echo "If port 12345 is not listening:"
echo "  1. Make sure you ran: python3 EchoServer.py"
echo "  2. The script should start QEMU automatically"
echo "  3. Check the QEMU output for errors"
echo ""
echo "If connection works but no response:"
echo "  1. The server_bin must be running INSIDE the QEMU guest"
echo "  2. Inside QEMU, run: ./server_bin (or /path/to/server_bin)"
echo "  3. The server should say: 'Server started inside QEMU. Listening on port 8080...'"
echo ""
echo "To verify the server is running in the guest:"
echo "  - Check QEMU console/output"
echo "  - Look for 'Server started inside QEMU' message"
echo "  - Or try connecting from inside the guest first"
