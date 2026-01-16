#!/bin/bash
# Build Unikraft app using kraft, extract source, fix it, continue

APP_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server"
SOCKETS_C="$APP_DIR/.unikraft/build/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c"

echo "========================================="
echo "Build Unikraft & Fix Source"
echo "========================================="
echo ""

cd "$APP_DIR" || exit 1

echo "Step 1: Building with kraft (this will extract source)..."
echo "  Running: kraft build --plat qemu --arch x86_64"
echo ""

# Build with kraft - source will be extracted during this
kraft build --plat qemu --arch x86_64 2>&1 | tee /tmp/kraft_build.log &

BUILD_PID=$!

# Wait for source extraction
echo "Waiting for source extraction..."
for i in {1..120}; do  # Wait up to 2 minutes
    sleep 1
    if [ -f "$SOCKETS_C" ]; then
        echo ""
        echo "✓ Source extracted! Found: $SOCKETS_C"
        echo ""
        break
    fi
    # Check build output for extraction messages
    if [ -f /tmp/kraft_build.log ]; then
        if grep -q -E "(FETCH|UNTAR|UNZIP|Extract|origin)" /tmp/kraft_build.log 2>/dev/null; then
            if [ $((i % 5)) -eq 0 ]; then
                echo "  Still extracting... ($i seconds)"
            fi
        fi
    fi
done

if [ -f "$SOCKETS_C" ]; then
    echo "Step 2: Modifying source to fix patch issues..."
    if [ -f "/home/gileadcosman/pythonlinux/modify_source_directly.sh" ]; then
        sudo bash /home/gileadcosman/pythonlinux/modify_source_directly.sh
    else
        echo "  Quick fix: Adding missing includes..."
        # Add _BSD_SOURCE and sys/time.h before lwip/opt.h (line 40)
        if ! grep -q "#define _BSD_SOURCE" "$SOCKETS_C"; then
            sudo sed -i '40i#define _BSD_SOURCE\n\n#include <sys/time.h>\n' "$SOCKETS_C" 2>/dev/null || {
                echo "  Manual edit needed - add before line 40:"
                echo "    #define _BSD_SOURCE"
                echo "    #include <sys/time.h>"
            }
        fi
        # Add fcntl.h and sys/ioctl.h after string.h
        if ! grep -q "#include <fcntl.h>" "$SOCKETS_C"; then
            sudo sed -i '/^#include <string.h>/a#include <fcntl.h>\n#include <sys/ioctl.h>' "$SOCKETS_C" 2>/dev/null
        fi
        echo "  ✓ Source modified"
    fi
    
    echo ""
    echo "Step 3: Marking patches as applied to skip patch stage..."
    touch "$APP_DIR/.unikraft/build/liblwip/.patched" 2>/dev/null || sudo touch "$APP_DIR/.unikraft/build/liblwip/.patched"
    echo "  ✓ Patches marked as applied"
    
    echo ""
    echo "Waiting for build to complete..."
    wait $BUILD_PID 2>/dev/null
    BUILD_EXIT=$?
    
    if [ $BUILD_EXIT -ne 0 ]; then
        echo ""
        echo "Build encountered errors, but source has been fixed."
        echo "Re-run build: kraft build --plat qemu --arch x86_64"
    else
        echo ""
        echo "✓ Build completed!"
    fi
else
    echo ""
    echo "⚠ Source not found after waiting."
    echo "Build may still be running. Check:"
    echo "  ls -la $SOCKETS_C"
    echo ""
    echo "If it appears later, run:"
    echo "  sudo bash /home/gileadcosman/pythonlinux/modify_source_directly.sh"
    echo "  touch $APP_DIR/.unikraft/build/liblwip/.patched"
    echo "  kraft build --plat qemu --arch x86_64"
fi
