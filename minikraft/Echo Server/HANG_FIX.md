# Fix for Hanging Connection Issue

## The Problem

The connection was hanging because **EchoServer.py was compiling the wrong source file**!

- `echo_server.c` actually contains the **CLIENT** code
- `echo_client.c` actually contains the **SERVER** code
- But `EchoServer.py` was trying to compile `echo_server.c` as the server

This meant the server binary was actually the client code, which would cause all sorts of connection issues.

## The Fix

I've fixed two things:

1. **Fixed EchoServer.py** - Now compiles `echo_client.c` as the server (correct!)
2. **Improved server code** - Better handling of reads/writes and error cases

## What to Do Now

1. **Delete the old binaries** (they were compiled from wrong source):
   ```bash
   cd "/home/gileadcosman/pythonlinux/Echo Server"
   rm -f server_bin client_bin initramfs.cpio.gz
   ```

2. **Recompile and run**:
   ```bash
   python3 EchoServer.py
   ```

3. **Wait for QEMU to boot** - You should see in the QEMU console:
   ```
   Server started inside QEMU. Listening on port 8080...
   Waiting for connection from host...
   ```

4. **Test the connection**:
   ```bash
   echo "Hello Server" | nc 127.0.0.1 12345
   ```

   You should see "Hello Server" echoed back immediately!

## If It Still Hangs

If you still have issues after recompiling:

1. **Check QEMU is running and port is listening**:
   ```bash
   ./test_connection.sh
   ```

2. **Check QEMU console** - Look for:
   - "Server started inside QEMU. Listening on port 8080..."
   - Any error messages
   - "Host connected!" when you try to connect

3. **Try the interactive client**:
   ```bash
   ./client_bin 127.0.0.1 12345
   ```

4. **Check with verbose netcat**:
   ```bash
   nc -v 127.0.0.1 12345
   # Type a message and press Enter
   ```

## Verification

After restarting, you should see:
- ✅ Port 12345 is listening (check with `netstat -tlnp | grep 12345`)
- ✅ QEMU console shows "Server started..."
- ✅ `echo "test" | nc 127.0.0.1 12345` returns "test" immediately
