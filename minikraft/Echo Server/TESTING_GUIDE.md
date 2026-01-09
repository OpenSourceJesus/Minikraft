# Echo Server Testing Guide

## Overview
After running `EchoServer.py` (or `build.py`), your echo server is running inside a QEMU guest with port forwarding:
- **Guest Server**: Port 8080 (inside QEMU)
- **Host Port**: 12345 (accessible from your host and network)
- **Forwarding**: Host `localhost:12345` → Guest `:8080`

## Testing Methods

### Method 1: Using the Built Client (Easiest)

```bash
# From your host machine
./client_bin 127.0.0.1 12345
```

Type messages and press Enter. The server will echo them back.

### Method 2: Using Netcat (nc)

```bash
# Connect to the server
nc 127.0.0.1 12345

# Or with verbose output
nc -v 127.0.0.1 12345
```

Type messages and press Enter. Press Ctrl+C or Ctrl+D to exit.

### Method 3: Using Telnet

```bash
# Connect via telnet
telnet 127.0.0.1 12345
```

If telnet isn't installed:
```bash
sudo apt-get install telnet  # Ubuntu/Debian
```

### Method 4: Using Python Script

```bash
# Create a test script
python3 -c "
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
s.connect(('127.0.0.1', 12345))
s.send(b'Hello from Python!\n')
response = s.recv(1024)
print('Response:', response.decode())
s.close()
"
```

### Method 5: Using curl (One-shot test)

```bash
# Send a message and see the echo
echo "Hello Server" | nc 127.0.0.1 12345

# Or with timeout
timeout 5 bash -c 'echo "Hello Server" | nc 127.0.0.1 12345'
```

### Method 6: Testing from External Machine

To test from another machine on your network:

1. **Find your host machine's IP address:**
   ```bash
   # On your host machine
   ip addr show
   # or
   hostname -I
   ```

2. **Ensure QEMU port forwarding allows external connections:**
   The current QEMU command uses `user` networking with `hostfwd=tcp::12345-:8080`. This forwards `0.0.0.0:12345` (all interfaces), so external connections should work.

3. **Connect from external machine:**
   ```bash
   # On external machine, replace YOUR_HOST_IP with actual IP
   nc YOUR_HOST_IP 12345
   # or
   ./client_bin YOUR_HOST_IP 12345
   # or
   telnet YOUR_HOST_IP 12345
   ```

4. **If external connections don't work:**
   - Check firewall on host machine:
     ```bash
     sudo ufw allow 12345/tcp
     # or
     sudo iptables -I INPUT -p tcp --dport 12345 -j ACCEPT
     ```
   - Verify QEMU is listening on all interfaces:
     ```bash
     netstat -tlnp | grep 12345
     # Should show: 0.0.0.0:12345 or ::12345
     ```

### Method 7: Automated Testing Script

Create a test script `test_echo.sh`:

```bash
#!/bin/bash
SERVER="127.0.0.1"
PORT="12345"

echo "Testing Echo Server..."
for msg in "Hello" "Test Message" "12345" "Echo Test"; do
    echo "Sending: $msg"
    response=$(echo "$msg" | nc -w 2 $SERVER $PORT)
    echo "Received: $response"
    echo "---"
    sleep 1
done
```

Make it executable and run:
```bash
chmod +x test_echo.sh
./test_echo.sh
```

### Method 8: Using Python for Extended Testing

Create `test_echo.py`:

```python
#!/usr/bin/env python3
import socket
import time

def test_echo_server(host='127.0.0.1', port=12345, messages=None):
    if messages is None:
        messages = [
            "Hello, Echo Server!",
            "This is a test message.",
            "Testing special chars: !@#$%^&*()",
            "Testing numbers: 1234567890",
            "Testing unicode: 🚀 Test"
        ]
    
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.settimeout(5)
        s.connect((host, port))
        print(f"Connected to {host}:{port}")
        
        for msg in messages:
            data = (msg + '\n').encode()
            print(f"Sending: {msg}")
            s.send(data)
            
            response = s.recv(1024).decode()
            print(f"Received: {response.strip()}")
            
            if response.strip() == msg:
                print("✓ Match!")
            else:
                print("✗ Mismatch!")
            print("-" * 40)
            time.sleep(0.5)
        
        s.close()
        print("Test completed!")
        
    except ConnectionRefusedError:
        print(f"Error: Could not connect to {host}:{port}")
        print("Make sure QEMU is running and the echo server is started inside the guest.")
    except socket.timeout:
        print("Error: Connection timed out")
    except Exception as e:
        print(f"Error: {e}")

if __name__ == "__main__":
    test_echo_server()
```

Run it:
```bash
python3 test_echo.py
```

## Verifying the Server is Running

1. **Check if QEMU port forwarding is active:**
   ```bash
   netstat -tlnp | grep 12345
   # or
   ss -tlnp | grep 12345
   ```

2. **Check if you can connect:**
   ```bash
   timeout 2 nc -zv 127.0.0.1 12345
   ```

3. **Inside QEMU guest (if accessible):**
   - Verify the server process is running
   - Check if it's listening on port 8080:
     ```bash
     netstat -tlnp | grep 8080
     ```

## Troubleshooting

### Connection Refused
- Ensure QEMU is running
- Verify the echo server is started inside the QEMU guest
- Check port forwarding is correctly configured

### No Response
- Check server logs inside QEMU guest
- Verify the server is accepting connections
- Test with `netcat` with verbose mode: `nc -v 127.0.0.1 12345`

### External Connections Don't Work
- Check host firewall rules
- Verify QEMU is forwarding to `0.0.0.0:12345` (all interfaces)
- Check network routing

### Port Already in Use
If port 12345 is already in use:
```bash
# Find what's using the port
sudo lsof -i :12345
# or
sudo netstat -tlnp | grep 12345
```

Modify the port in `EchoServer.py` (line 78) to use a different port.

## Quick Test Command

```bash
# One-liner to test the server (if using EchoServer.py port 12345)
echo "Hello Echo Server!" | nc 127.0.0.1 12345

# If your QEMU is using port 8001 instead:
echo "Hello Echo Server!" | nc 127.0.0.1 8001
```

You should see: `Hello Echo Server!`

## IMPORTANT: Server Must Be Running Inside QEMU Guest

**The most common issue is that the server is not running inside the QEMU guest!**

### Steps to Fix:

1. **Access the QEMU guest console:**
   - If QEMU has a GUI window, use that terminal
   - If using `-nographic`, the terminal running QEMU IS the console
   - If using serial, check the QEMU window or terminal

2. **Inside the QEMU guest, start the server:**
   ```bash
   # You need to copy/get server_bin into the guest first
   # Then run:
   ./server_bin
   # or if it's in a different location:
   /path/to/server_bin
   ```

3. **You should see:**
   ```
   Server started inside QEMU. Listening on port 8080...
   Waiting for connection from host...
   ```

4. **Now test from host:**
   ```bash
   echo "Hello Server" | nc 127.0.0.1 12345
   ```

### Common Port Mismatches:

- **If your QEMU forwards 8001→8000** (not 12345→8080):
  - Make sure your server runs on port **8000** inside guest
  - Test using: `nc 127.0.0.1 8001`

- **If using EchoServer.py default (12345→8080):**
  - Make sure your server runs on port **8080** inside guest  
  - Test using: `nc 127.0.0.1 12345`

### Getting server_bin into the Guest:

Options:
1. **9p filesystem (shared folder)** - Add to QEMU: `-virtfs local,path=/path/to/Echo Server,mount_tag=host0,security_model=passthrough -device virtio-9p-pci,fsdev=host0,mount_tag=host0`
2. **Copy via network** (if guest has network tools)
3. **Include in initramfs/image** before booting
4. **Use minikraft with file support** - check minikraft documentation
