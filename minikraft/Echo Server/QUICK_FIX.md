# Quick Fix: Echo Server Not Responding

## Your Current Situation

✅ **QEMU is running** (process ID 12308)  
✅ **Port 8001 is listening** on the host  
❌ **No response when connecting** - Server is NOT running inside the guest  

Your QEMU is configured with:
- Host port: **8001** → Guest port: **8000**

## Solution

### Step 1: Access QEMU Guest Console

Your QEMU has a GUI window (`-display gtk`), so:
1. **Look for the QEMU window** - there should be a terminal/console visible
2. **OR** check the terminal where QEMU was started
3. **OR** use the serial console (if configured)

### Step 2: Start the Server Inside Guest

Once you have access to the guest console/shell:

1. **First, check if you have server_bin available:**
   ```bash
   ls -la server_bin
   # or
   find . -name server_bin
   ```

2. **If server_bin is not in the guest, you need to get it there:**
   
   **Option A: If minikraft supports file sharing:**
   - Check minikraft documentation for file access
   
   **Option B: Use 9p filesystem (if supported):**
   - Restart QEMU with 9p support to share files
   
   **Option C: Include in the image/initramfs:**
   - Rebuild your minikraft image with server_bin included

3. **Once server_bin is available, run it:**
   ```bash
   ./server_bin
   ```
   
   **NOTE:** Your server needs to listen on port **8000** (not 8080) because QEMU forwards 8001→8000
   
   If your server is hardcoded to port 8080, you have two options:
   - **Option 1:** Modify `echo_server.c` to use port 8000, recompile, and restart
   - **Option 2:** Restart QEMU with port forwarding: `hostfwd=tcp::12345-:8080`

### Step 3: Test from Host

After the server is running in the guest, test from your host:

```bash
# Test connection
echo "Hello Server" | nc 127.0.0.1 8001

# Or use the client
./client_bin 127.0.0.1 8001
```

## Alternative: Fix Port Configuration

If you want to use the EchoServer.py configuration (12345→8080):

1. **Stop current QEMU:**
   ```bash
   pkill -f "qemu-system-x86_64.*minikraft"
   ```

2. **Run EchoServer.py:**
   ```bash
   cd "/home/gileadcosman/pythonlinux/Echo Server"
   python3 EchoServer.py
   ```

3. **Inside the QEMU guest, start server_bin:**
   ```bash
   ./server_bin  # This listens on port 8080
   ```

4. **Test from host:**
   ```bash
   echo "Hello Server" | nc 127.0.0.1 12345
   ```

## Troubleshooting Commands

**Check if server is running in guest:**
```bash
# Inside QEMU guest:
ps aux | grep server_bin
netstat -tlnp | grep 8000  # or 8080 depending on config
```

**Check port forwarding from host:**
```bash
# On host:
netstat -tlnp | grep 8001
nc -zv 127.0.0.1 8001
```

**Test with verbose output:**
```bash
# This will show connection status
nc -v 127.0.0.1 8001
# Type a message and press Enter
```

## Summary

**The root cause:** The echo server (`server_bin`) is not running inside the QEMU guest. You need to:
1. Access the QEMU guest console
2. Get `server_bin` into the guest (if not already there)
3. Run `./server_bin` inside the guest
4. Then test from the host using port 8001 (or 12345 if using EchoServer.py config)
