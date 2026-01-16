#!/bin/bash
# Extract source manually and then fix it, or fix during build

BUILD_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build"
PATCH_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches"
APP_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server"

echo "========================================="
echo "Extract Source & Fix Approach"
echo "========================================="
echo ""

# Step 1: Skip problematic patches so build can proceed to extraction
echo "Step 1: Skipping problematic patches..."
cd "$PATCH_DIR" || exit 1

for patch in "0001-timeval-for-socket-c.patch" \
             "0002-Don-t-provide-file-status-flags-when-we-have-a-libc.patch" \
             "0010-src-api-Make-sockets.c-compatible-with-Musl.patch"; do
    if [ -f "$patch" ] && [ ! -f "${patch}.skip" ]; then
        echo "  Skipping: $patch"
        sudo mv "$patch" "${patch}.skip" 2>/dev/null || {
            echo "    (Run manually: sudo mv $PATCH_DIR/$patch $PATCH_DIR/${patch}.skip)"
        }
    fi
done

echo ""
echo "Step 2: Try to build - it should extract source even if some patches fail..."
echo "  cd $APP_DIR"
echo "  make fetch  # Just fetch/extract, don't build"
echo ""
echo "Or if that doesn't work, run make and let it fail at patch stage,"
echo "then source should be extracted and you can modify it."
echo ""

# Check if source is already extracted
SOCKETS_C="${BUILD_DIR}/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c"
if [ -f "$SOCKETS_C" ]; then
    echo "✓ Source already extracted at: $SOCKETS_C"
    echo ""
    echo "Step 3: Modify source directly..."
    /home/gileadcosman/pythonlinux/modify_source_directly.sh
else
    echo "Source not yet extracted. Options:"
    echo ""
    echo "Option A: Let build extract source (patches may fail, but source is extracted)"
    echo "  cd $APP_DIR"
    echo "  make fetch 2>&1 | head -50  # Extract source"
    echo ""
    echo "Option B: Build and let it fail - source should be extracted before patch stage"
    echo "  cd $APP_DIR"
    echo "  make 2>&1 | tee /tmp/build.log"
    echo "  # Check if source was extracted even though patches failed"
    echo ""
    echo "Then run: sudo /home/gileadcosman/pythonlinux/modify_source_directly.sh"
fi
