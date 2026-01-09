# QEMU Horizontal Stretching/Cutoff Fix Guide

## Problem
QEMU emulating VGA mode 13h (320x200) shows horizontal stretching and right-side cutoff. This is due to how QEMU interprets the 4:3 aspect ratio of mode 13h.

## Solutions (Try in Order)

### 1. Change Display Backend (Current Attempt)
Currently using GTK backend with zoom-to-fit disabled. To try other options:

**GTK (current):**
```bash
-display gtk,zoom-to-fit=off
```

**SDL:**
```bash
-display sdl,gl=off
```

**VNC (requires vncviewer):**
```bash
-display vnc=:0
# Then connect with: vncviewer localhost:5900
```

### 2. Try Different VGA Devices
Instead of `-vga std`, try:
```bash
-vga qxl
# or
-device VGA
```

### 3. Manual Window Resize
After QEMU starts, manually resize the window to proper aspect ratio:
- Mode 13h is 320x200 pixels, but uses 4:3 aspect ratio
- Try resizing window to maintain correct proportions

### 4. Accept Limitation (Application-Level Fix)
Since QEMU's VGA emulation has this limitation, design your application to:
- Keep important UI elements on the left side (x < 250)
- Position critical game elements in the visible area
- Use the test squares to determine visible boundaries

### 5. Run on Real Hardware
For accurate mode 13h display, test on real hardware with VGA or use Bochs emulator which may handle mode 13h differently.

## Technical Details
- Mode 13h uses non-square pixels to achieve 4:3 aspect ratio on standard monitors
- QEMU's VGA emulation appears to ignore CRTC horizontal timing register changes
- This is a known limitation, not a bug in your code

