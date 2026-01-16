#!/bin/bash
# Comprehensive fix for all lwip patch issues

PATCH_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches"
BUILD_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build"

echo "========================================="
echo "Fixing lwip patch issues"
echo "========================================="
echo ""

# Step 1: Delete skipped patches (they're already in source)
echo "Step 1: Removing already-applied patches..."
PATCHES_TO_DELETE=(
    "0001-timeval-for-socket-c.patch.skip"
    "0002-Don-t-provide-file-status-flags-when-we-have-a-libc.patch.skip"
)

for patch_file in "${PATCHES_TO_DELETE[@]}"; do
    full_path="${PATCH_DIR}/${patch_file}"
    if [ -f "$full_path" ]; then
        echo "  Deleting: $patch_file"
        sudo rm -f "$full_path" 2>/dev/null || echo "    (requires sudo)"
    fi
done

# Step 2: Fix patch 0010 to work without patch 0001
echo ""
echo "Step 2: Fixing patch 0010 (depends on skipped patch 0001)..."
PATCH_0010="${PATCH_DIR}/0010-src-api-Make-sockets.c-compatible-with-Musl.patch"

if [ -f "$PATCH_0010" ]; then
    # Check if it's already been fixed (contains both _BSD_SOURCE and sys/time.h)
    if grep -q "#include <sys/time.h>" "$PATCH_0010" && grep -q "#define _BSD_SOURCE" "$PATCH_0010"; then
        echo "  ✓ Patch 0010 already includes both changes"
    else
        echo "  Updating patch 0010..."
        sudo cp "$PATCH_0010" "${PATCH_0010}.backup"
        # The fix script will update it
        if [ -f "/home/gileadcosman/pythonlinux/fix_patch_0010.sh" ]; then
            sudo bash /home/gileadcosman/pythonlinux/fix_patch_0010.sh
        else
            echo "    Warning: fix_patch_0010.sh not found, patch needs manual update"
        fi
    fi
else
    echo "  Patch 0010 not found"
fi

echo ""
echo "========================================="
echo "Next steps:"
echo "========================================="
echo "1. Clean the build directory:"
echo "   rm -rf $BUILD_DIR"
echo ""
echo "2. For configure prompts, use non-interactive mode:"
echo "   export DEBIAN_FRONTEND=noninteractive"
echo "   # Or add --yes flags to kraft commands if available"
echo ""
echo "3. Retry your build:"
echo "   sudo python3 mklinux.py --run --tap --unikraft --app-path ./unikraft-echo-server @test_echo_server.c"
echo ""
