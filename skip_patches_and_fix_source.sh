#!/bin/bash
# Skip problematic patches and modify source directly instead
# This is cleaner than fighting with patch compatibility

PATCH_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches"
BUILD_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build"

echo "========================================="
echo "Skip Patches & Modify Source Directly"
echo "========================================="
echo ""
echo "This approach:"
echo "  1. Skips problematic patches (0001, 0002, 0010)"
echo "  2. Modifies source files directly after extraction"
echo "  3. No patch compatibility issues!"
echo ""

# Step 1: Skip problematic patches
echo "Step 1: Skipping problematic patches..."
cd "$PATCH_DIR" || exit 1

# Rename patches to skip them
for patch in "0001-timeval-for-socket-c.patch" \
             "0002-Don-t-provide-file-status-flags-when-we-have-a-libc.patch" \
             "0010-src-api-Make-sockets.c-compatible-with-Musl.patch"; do
    if [ -f "$patch" ] && [ ! -f "${patch}.skip" ]; then
        echo "  Skipping: $patch"
        sudo mv "$patch" "${patch}.skip" 2>/dev/null || {
            echo "    (requires sudo - run manually: sudo mv $patch ${patch}.skip)"
        }
    elif [ -f "${patch}.skip" ]; then
        echo "  Already skipped: $patch"
    fi
done

echo ""
echo "Step 2: Creating post-extraction modification script..."
echo ""
echo "After the build extracts source, run:"
echo "  sudo /home/gileadcosman/pythonlinux/modify_source_directly.sh"
echo ""
echo "Or modify these files directly:"
echo "  ${BUILD_DIR}/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c"
echo "  ${BUILD_DIR}/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/include/lwip/sockets.h"
echo ""
echo "Changes needed in sockets.c:"
echo "  1. Add after line 39 (before #include \"lwip/opt.h\"):"
echo "     #define _BSD_SOURCE"
echo "     #include <sys/time.h>"
echo "  2. Add after #include <string.h>:"
echo "     #include <fcntl.h>"
echo "     #include <sys/ioctl.h>"
echo "  3. Remove sin_len/sin6_len and sa_len references"
echo ""
echo "Step 3: Clean and rebuild"
echo "  rm -rf $BUILD_DIR"
echo "  make  # or your build command"
echo "  # Then run: sudo /home/gileadcosman/pythonlinux/modify_source_directly.sh"
echo "  # Then build continues normally"
echo ""
