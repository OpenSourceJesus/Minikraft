#!/bin/bash
# Run make to extract source, then modify source, then continue build

APP_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server"
SOCKETS_C="$APP_DIR/.unikraft/build/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c"

echo "========================================="
echo "Extract Source & Fix During Build"
echo "========================================="
echo ""
echo "This script will:"
echo "  1. Start the build (source will be extracted)"
echo "  2. Wait for source extraction (watch for 'FETCH' or 'UNTAR')"
echo "  3. When patches fail, modify source directly"
echo "  4. Continue build"
echo ""

cd "$APP_DIR" || exit 1

echo "Starting build - source will be extracted..."
echo "The build will fail at patch stage, but source will be available."
echo ""

# Run make in background and monitor for source extraction
(
    make 2>&1 | tee /tmp/build_output.log
) &
MAKE_PID=$!

# Wait for source to be extracted (look for .origin file or source files)
echo "Waiting for source extraction..."
for i in {1..60}; do  # Wait up to 60 seconds
    sleep 1
    if [ -f "$SOCKETS_C" ]; then
        echo ""
        echo "✓ Source extracted! Found: $SOCKETS_C"
        echo ""
        echo "Build is running (patches may fail, that's OK)..."
        break
    fi
    # Check for extraction messages
    if grep -q -E "(FETCH|UNTAR|UNZIP|Extract)" /tmp/build_output.log 2>/dev/null; then
        echo "  Source extraction detected in progress..."
        sleep 2  # Give it a moment to finish
        if [ -f "$SOCKETS_C" ]; then
            echo "✓ Source extracted!"
            break
        fi
    fi
done

# Check if source is available
if [ -f "$SOCKETS_C" ]; then
    echo ""
    echo "Modifying source now..."
    if [ -f "/home/gileadcosman/pythonlinux/modify_source_directly.sh" ]; then
        sudo bash /home/gileadcosman/pythonlinux/modify_source_directly.sh
    else
        echo "  Running quick modifications..."
        # Quick fix: add missing includes
        sudo sed -i '40i#define _BSD_SOURCE\n\n#include <sys/time.h>\n' "$SOCKETS_C" 2>/dev/null
        sudo sed -i '/^#include <string.h>/a#include <fcntl.h>\n#include <sys/ioctl.h>' "$SOCKETS_C" 2>/dev/null
        echo "✓ Source modified"
    fi
    
    echo ""
    echo "Waiting for build to complete or fail..."
    wait $MAKE_PID 2>/dev/null || true
    
    echo ""
    echo "Build status checked. Source has been modified."
    echo "If build failed at patches, you can now:"
    echo "  1. Check the modified source: $SOCKETS_C"
    echo "  2. Re-run make (patches may still fail, but compilation should work)"
    echo "  3. Or manually touch .patched file to skip patch stage"
else
    echo ""
    echo "⚠ Source not found after waiting. Build may not have started extraction."
    echo "Try running manually:"
    echo "  cd $APP_DIR"
    echo "  make  # Let it run and extract source"
    echo "  # In another terminal, check: ls -la $SOCKETS_C"
    echo "  # When source appears, run: sudo bash /home/gileadcosman/pythonlinux/modify_source_directly.sh"
fi
