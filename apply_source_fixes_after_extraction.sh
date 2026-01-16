#!/bin/bash
# Apply source fixes after kraft extracts source but before compilation
# This runs automatically or can be run manually

APP_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server"
SOCKETS_C="$APP_DIR/.unikraft/build/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c"

echo "Applying source fixes to lwip sockets.c..."

if [ ! -f "$SOCKETS_C" ]; then
    echo "Source file not found: $SOCKETS_C"
    echo "Wait for kraft to extract source first, then run this script."
    exit 1
fi

echo "Found source file. Applying fixes..."

# Fix 1: Add _BSD_SOURCE and sys/time.h before lwip/opt.h
if ! grep -q "#define _BSD_SOURCE" "$SOCKETS_C"; then
    echo "  Adding #define _BSD_SOURCE and #include <sys/time.h>..."
    # Insert before line 40 (#include "lwip/opt.h")
    sudo sed -i '40i#define _BSD_SOURCE\n\n#include <sys/time.h>\n' "$SOCKETS_C" 2>/dev/null || {
        # Alternative: use awk
        awk 'NR==40 {print "#define _BSD_SOURCE"; print ""; print "#include <sys/time.h>"; print ""} 1' "$SOCKETS_C" | sudo tee "$SOCKETS_C.tmp" > /dev/null && sudo mv "$SOCKETS_C.tmp" "$SOCKETS_C"
    }
    echo "  ✓ Added _BSD_SOURCE and sys/time.h"
else
    echo "  ✓ _BSD_SOURCE already present"
fi

# Fix 2: Add fcntl.h and sys/ioctl.h after string.h
if ! grep -q "#include <fcntl.h>" "$SOCKETS_C"; then
    echo "  Adding #include <fcntl.h> and #include <sys/ioctl.h>..."
    sudo sed -i '/^#include <string.h>/a#include <fcntl.h>\n#include <sys/ioctl.h>' "$SOCKETS_C" 2>/dev/null || {
        awk '/^#include <string.h>/ {print; print "#include <fcntl.h>"; print "#include <sys/ioctl.h>"; next} 1' "$SOCKETS_C" | sudo tee "$SOCKETS_C.tmp" > /dev/null && sudo mv "$SOCKETS_C.tmp" "$SOCKETS_C"
    }
    echo "  ✓ Added fcntl.h and sys/ioctl.h"
else
    echo "  ✓ fcntl.h already present"
fi

# Fix 3: Remove sin_len/sin6_len and sa_len references (Musl compatibility)
echo "  Removing sin_len/sin6_len references for Musl compatibility..."
sudo sed -i 's/(sin)->sin_len = sizeof(struct sockaddr_in);//g' "$SOCKETS_C" 2>/dev/null
sudo sed -i 's/(sin6)->sin6_len = sizeof(struct sockaddr_in6);//g' "$SOCKETS_C" 2>/dev/null
# Remove sa_len checks (multi-line patterns)
sudo sed -i '/if (\*addrlen > tempaddr\.sa\.sa_len)/,/}/d' "$SOCKETS_C" 2>/dev/null
sudo sed -i '/if (\*fromlen < saddr\.sa\.sa_len)/,/}/d' "$SOCKETS_C" 2>/dev/null
sudo sed -i '/if (\*namelen > saddr\.sa\.sa_len)/,/}/d' "$SOCKETS_C" 2>/dev/null
echo "  ✓ Removed sin_len/sa_len references"

# Fix 4: Add SIN_ZERO_LEN if needed
if ! grep -q "#define SIN_ZERO_LEN" "$SOCKETS_C"; then
    echo "  Adding SIN_ZERO_LEN define..."
    sudo sed -i '/^#if LWIP_IPV4$/a#define SIN_ZERO_LEN 8' "$SOCKETS_C" 2>/dev/null || {
        awk '/^#if LWIP_IPV4$/ {print; print "#define SIN_ZERO_LEN 8"; next} 1' "$SOCKETS_C" | sudo tee "$SOCKETS_C.tmp" > /dev/null && sudo mv "$SOCKETS_C.tmp" "$SOCKETS_C"
    }
    echo "  ✓ Added SIN_ZERO_LEN"
fi

echo ""
echo "✓ All fixes applied to $SOCKETS_C"
echo ""
echo "You can now continue the build:"
echo "  kraft build -p qemu -m x86_64"
