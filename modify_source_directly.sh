#!/bin/bash
# Alternative to patches: Modify source directly
# This modifies the source files after they're extracted but before compilation

BUILD_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build"
SOCKETS_C="${BUILD_DIR}/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c"
SOCKETS_H="${BUILD_DIR}/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/include/lwip/sockets.h"

echo "========================================="
echo "Direct Source Modification (Alternative to Patches)"
echo "========================================="
echo ""
echo "This script modifies source files directly instead of using patches."
echo "You can run this after patches are applied (or skip patches entirely)."
echo ""

if [ ! -f "$SOCKETS_C" ]; then
    echo "Error: Source file not found. Build first to extract source."
    echo "  Run: make (or let the build extract source)"
    exit 1
fi

echo "Modifying sockets.c to add missing includes..."

# Add _BSD_SOURCE and sys/time.h if not present
if ! grep -q "#define _BSD_SOURCE" "$SOCKETS_C"; then
    # Insert after the comment block, before #include "lwip/opt.h"
    sudo sed -i '/^\*\//a\\n#define _BSD_SOURCE\n\n#include <sys/time.h>\n' "$SOCKETS_C" 2>/dev/null || {
        # If sed doesn't work, use a different approach
        echo "  Using alternative insertion method..."
        # Find the line with #include "lwip/opt.h" and insert before it
        awk '/^#include "lwip\/opt.h"/ { print "#define _BSD_SOURCE"; print ""; print "#include <sys/time.h>"; print ""; } 1' "$SOCKETS_C" | sudo tee "$SOCKETS_C.tmp" > /dev/null && sudo mv "$SOCKETS_C.tmp" "$SOCKETS_C"
    }
    echo "  ✓ Added #define _BSD_SOURCE and #include <sys/time.h>"
else
    echo "  ✓ _BSD_SOURCE already present"
fi

# Add fcntl.h and sys/ioctl.h if not present
if ! grep -q "#include <fcntl.h>" "$SOCKETS_C"; then
    # Find #include <string.h> and add after it
    sudo sed -i '/^#include <string.h>/a\\n#include <fcntl.h>\n#include <sys/ioctl.h>' "$SOCKETS_C" 2>/dev/null || {
        awk '/^#include <string.h>/ { print; print ""; print "#include <fcntl.h>"; print "#include <sys/ioctl.h>"; next; } 1' "$SOCKETS_C" | sudo tee "$SOCKETS_C.tmp" > /dev/null && sudo mv "$SOCKETS_C.tmp" "$SOCKETS_C"
    }
    echo "  ✓ Added #include <fcntl.h> and #include <sys/ioctl.h>"
else
    echo "  ✓ fcntl.h already present"
fi

# Remove sin_len and sin6_len references (make Musl-compatible)
echo ""
echo "Removing sin_len/sin6_len references for Musl compatibility..."
sudo sed -i 's/(sin)->sin_len = sizeof(struct sockaddr_in);//g' "$SOCKETS_C" 2>/dev/null
sudo sed -i 's/(sin6)->sin6_len = sizeof(struct sockaddr_in6);//g' "$SOCKETS_C" 2>/dev/null
sudo sed -i '/if (\*addrlen > tempaddr\.sa\.sa_len)/,/}/d' "$SOCKETS_C" 2>/dev/null
sudo sed -i '/if (\*fromlen < saddr\.sa\.sa_len)/,/}/d' "$SOCKETS_C" 2>/dev/null
sudo sed -i '/if (\*namelen > saddr\.sa\.sa_len)/,/}/d' "$SOCKETS_C" 2>/dev/null
echo "  ✓ Removed sin_len/sa_len references"

echo ""
echo "========================================="
echo "✓ Source files modified directly"
echo "========================================="
echo ""
echo "You can now:"
echo "  1. Skip problematic patches (delete or rename them)"
echo "  2. Build normally - your direct modifications will be used"
echo "  3. Note: These changes persist until you clean the build directory"
echo ""
