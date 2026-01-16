#!/bin/bash
# Complete fix: Skip patches, extract source, modify it, then build

APP_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server"
PATCH_DIR="$APP_DIR/.unikraft/libs/lwip/patches"
BUILD_DIR="$APP_DIR/.unikraft/build"
SOCKETS_C="$BUILD_DIR/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c"

echo "========================================="
echo "Complete Fix: Skip Patches + Modify Source"
echo "========================================="
echo ""

# Step 1: Skip problematic patches
echo "Step 1: Skipping problematic patches..."
cd "$PATCH_DIR" || exit 1

for patch in "0001-timeval-for-socket-c.patch" \
             "0002-Don-t-provide-file-status-flags-when-we-have-a-libc.patch" \
             "0010-src-api-Make-sockets.c-compatible-with-Musl.patch"; do
    if [ -f "$patch" ] && [ ! -f "${patch}.skip" ]; then
        echo "  Skipping: $patch"
        sudo mv "$patch" "${patch}.skip" 2>/dev/null || {
            echo "    ⚠ Run manually: sudo mv $PATCH_DIR/$patch $PATCH_DIR/${patch}.skip"
        }
    elif [ -f "${patch}.skip" ]; then
        echo "  ✓ Already skipped: $patch"
    fi
done

echo ""
echo "Step 2: Extracting source (this may take a moment)..."
cd "$APP_DIR" || exit 1

# Try to extract source - this should work even if patches are skipped
if command -v make >/dev/null 2>&1; then
    echo "  Running: make fetch (to extract source)..."
    make fetch 2>&1 | grep -E "(FETCH|EXTRACT|UNTAR|UNZIP|error|Error)" | head -20 || true
else
    echo "  ⚠ make not found, trying to build directly (will extract source)..."
fi

# Wait a moment for extraction
sleep 2

# Check if source is now available
if [ -f "$SOCKETS_C" ]; then
    echo ""
    echo "✓ Source extracted! Modifying now..."
    echo ""
    
    # Modify source directly
    if [ -f "/home/gileadcosman/pythonlinux/modify_source_directly.sh" ]; then
        sudo bash /home/gileadcosman/pythonlinux/modify_source_directly.sh
    else
        echo "  Running manual modifications..."
        # Add _BSD_SOURCE and sys/time.h before lwip/opt.h
        if ! grep -q "#define _BSD_SOURCE" "$SOCKETS_C"; then
            sudo sed -i '40i#define _BSD_SOURCE\n\n#include <sys/time.h>\n' "$SOCKETS_C" 2>/dev/null || {
                echo "    Manual modification needed - add these lines before line 40 (#include \"lwip/opt.h\"):"
                echo "      #define _BSD_SOURCE"
                echo "      #include <sys/time.h>"
            }
        fi
        
        # Add fcntl.h and sys/ioctl.h after string.h
        if ! grep -q "#include <fcntl.h>" "$SOCKETS_C"; then
            sudo sed -i '/^#include <string.h>/a#include <fcntl.h>\n#include <sys/ioctl.h>' "$SOCKETS_C" 2>/dev/null
        fi
    fi
    
    echo ""
    echo "✓ Source modified!"
    echo ""
    echo "Step 3: Now you can build:"
    echo "  cd $APP_DIR"
    echo "  make"
    echo ""
else
    echo ""
    echo "⚠ Source not yet extracted. Options:"
    echo ""
    echo "Option A: Run make and let it extract source (patches will fail, but source will be there):"
    echo "  cd $APP_DIR"
    echo "  make 2>&1 | tee /tmp/build.log"
    echo "  # Source should be in: $SOCKETS_C"
    echo "  # Then run: sudo bash /home/gileadcosman/pythonlinux/modify_source_directly.sh"
    echo ""
    echo "Option B: Extract manually if you have the archive"
    echo ""
fi
