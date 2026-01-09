# Fix for Hanging Connection

## Current Situation
- ✅ QEMU is running
- ✅ Port 12345 is listening and accepting connections
- ❌ Server startup message not visible
- ❌ Connection hangs when sending data

## Diagnosis

The connection succeeds but hangs, which means:
1. Port forwarding is working
2. Something is accepting connections
3. But the server isn't responding

## Solutions to Try

### Solution 1: Restart with Debug Output

I've updated the code to add debug output. You need to:

1. **Stop current QEMU:**
   ```bash
   pkill -f "qemu-system.*minikraft"
   ```

2. **Delete old binaries to force rebuild:**
   ```bash
   cd "/home/gileadcosman/pythonlinux/Echo Server"
   rm -f server_bin initramfs.cpio.gz
   ```

3. **Recompile and run:**
   ```bash
   python3 EchoServer.py
   ```

4. **Watch the terminal output** - You should now see:
   ```
   === Echo Server Init Starting ===
   Mounting /proc...
   Mounting /sys...
   ...
   Starting echo server...
   Server started inside QEMU. Listening on port 8080...
   ```

### Solution 2: Check QEMU Console

The QEMU window should show boot messages. Look for:
- Init startup messages
- Server startup message
- Any error messages

If using GUI, check the QEMU window. If using terminal, the output should be in the terminal where you ran `python3 EchoServer.py`.

### Solution 3: Test with Verbose Output

Try connecting with more verbose output:
```bash
# Terminal 1: Run QEMU and watch output
python3 EchoServer.py

# Terminal 2: Test connection
timeout 3 bash -c 'echo "test" | nc -v 127.0.0.1 12345'
```

### Solution 4: Verify Server is Running in Guest

If you can access the QEMU guest console, check:
```bash
# Inside QEMU guest:
ps aux | grep server_bin
netstat -tlnp | grep 8080
```

## What Changed

1. **Added debug output to init program** - Now prints messages when starting
2. **Added error handling** - Will show errors if server_bin can't be found or executed
3. **Added serial output capture** - `-serial stdio` flag to capture console output

## Expected Behavior After Fix

When you restart QEMU, you should see in the terminal:
1. Init messages showing filesystem mounting
2. "Starting echo server..." message
3. "Server started inside QEMU. Listening on port 8080..."
4. "Waiting for connection from host..."

Then when you connect:
- `nc` should connect successfully
- Sending data should get an immediate echo response
- No hanging!
