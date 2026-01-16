#!/bin/bash
# Clean the build directory to force patches to be reapplied (skipped ones won't be applied)

BUILD_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build"

echo "Cleaning Unikraft build directory to force patch reapplication..."
echo ""
echo "This will remove: $BUILD_DIR"
echo ""
read -p "Continue? (y/N) " -n 1 -r
echo

if [[ $REPLY =~ ^[Yy]$ ]]; then
    if [ -d "$BUILD_DIR" ]; then
        echo "Removing build directory..."
        rm -rf "$BUILD_DIR"
        echo "✓ Build directory cleaned"
        echo ""
        echo "Now retry your build command:"
        echo "  sudo python3 mklinux.py --run --tap --unikraft --app-path ./unikraft-echo-server @test_echo_server.c"
    else
        echo "Build directory doesn't exist, nothing to clean"
    fi
else
    echo "Cancelled"
    exit 1
fi
