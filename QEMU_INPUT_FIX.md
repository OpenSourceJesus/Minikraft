# Fixing QEMU Input Issues

If you can't type in the QEMU window or terminal, here are solutions:

## Problem: Can't Type in QEMU Window

This is a common issue with QEMU. The keyboard input might not be captured by the QEMU window.

## Solutions

### Solution 1: Use Nographic Mode (RECOMMENDED)

Run QEMU in terminal-only mode where you can type directly:

```bash
cd minikraft
python3 build.py run --nographic
```

**Advantages:**
- ✅ All input/output in your terminal
- ✅ No window focus issues
- ✅ Easy to copy/paste
- ✅ Works over SSH

**To exit:** Press `Ctrl+A` then `X`

**To switch to monitor:** Press `Ctrl+A` then `C` (then type `quit` to exit)

### Solution 2: Fix GTK Window Input

If using the GUI window:

1. **Click on the QEMU window** to give it focus
2. **Press `Ctrl+Alt+G`** to grab keyboard/mouse (you'll see "QEMU: Guest has control" in the title bar)
3. **Press `Ctrl+Alt+G` again** to release keyboard/mouse back to host

**Note:** The window title should show "QEMU: Guest has control" when input is captured.

### Solution 3: Use VNC Mode

Run QEMU with VNC and connect via VNC viewer:

```bash
# Terminal 1: Start QEMU with VNC
cd minikraft
python3 build.py run --vnc

# Terminal 2: Connect with VNC viewer
vncviewer localhost:5900
# Or use any VNC client
```

**Advantages:**
- ✅ Better input handling
- ✅ Can connect remotely
- ✅ Works well over network

### Solution 4: Use Serial Console

The echo server outputs to serial console. You can monitor it separately:

```bash
# In one terminal, run QEMU normally
cd minikraft
python3 build.py run

# In another terminal, connect to serial (if using socket)
# Or just check the terminal output where QEMU is running
```

## Quick Test: Nographic Mode

The easiest solution is to use nographic mode:

```bash
cd minikraft
python3 build.py run --nographic --network tap
```

Then in **another terminal**, test the echo server:

```bash
python3 test_minikraft_echo.py 192.168.100.2 8080
```

## Understanding QEMU Input Modes

### GTK Mode (Default)
- Opens a GUI window
- Requires clicking window to focus
- Press `Ctrl+Alt+G` to grab/release input
- Good for: Visual debugging, graphics

### Nographic Mode (`--nographic`)
- All I/O in terminal
- Direct keyboard input
- Good for: Server testing, SSH access, automation

### VNC Mode (`--vnc`)
- VNC server on port 5900
- Connect with VNC viewer
- Good for: Remote access, better input handling

## Testing the Echo Server

Since you can't type in QEMU, you don't need to! The echo server runs automatically. Just:

1. **Start Minikraft** (in one terminal):
   ```bash
   cd minikraft
   python3 build.py run --nographic --network tap
   ```

2. **Test from host** (in another terminal):
   ```bash
   python3 test_minikraft_echo.py 192.168.100.2 8080
   ```

The echo server will automatically process packets and echo them back. You'll see output in the QEMU terminal showing packets being received and echoed.

## Troubleshooting

### Still can't type in nographic mode?

1. Make sure you're in the terminal where QEMU is running
2. Try pressing `Enter` first to wake up the terminal
3. Check if QEMU is actually running: `ps aux | grep qemu`

### QEMU window doesn't respond to clicks?

1. Try clicking multiple times
2. Check window title - should show "QEMU: Guest has control"
3. Try `Ctrl+Alt+G` to toggle input grab
4. Use nographic mode instead

### Want to see both GUI and terminal output?

The serial console output goes to the terminal even in GUI mode. Check the terminal where you ran `python3 build.py run` for echo server logs.

## Recommended Setup for Testing

For testing the echo server with external packets:

```bash
# Terminal 1: Run Minikraft in nographic mode
cd minikraft
sudo python3 build.py run --nographic --network tap

# Terminal 2: Test echo server
python3 test_minikraft_echo.py 192.168.100.2 8080
```

This way:
- ✅ You can see all output in terminal
- ✅ No input issues
- ✅ Easy to monitor packet processing
- ✅ Can test from another terminal

## Exit QEMU

- **Nographic mode:** `Ctrl+A` then `X`
- **GUI mode:** `Ctrl+Alt+2` (switch to monitor), then type `quit`
- **Or:** `pkill qemu-system-x86_64` from another terminal
