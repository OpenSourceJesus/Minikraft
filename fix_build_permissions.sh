#!/bin/bash
# Fix build directory permissions so user can create subdirectories

APP_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server"
BUILD_DIR="$APP_DIR/.unikraft/build"

echo "Fixing build directory permissions..."

if [ -d "$BUILD_DIR" ]; then
    echo "Changing ownership of $BUILD_DIR to $USER..."
    sudo chown -R $USER:$USER "$BUILD_DIR" 2>/dev/null || {
        echo "⚠ Could not change ownership (may need sudo password)"
        echo "Run manually: sudo chown -R $USER:$USER $BUILD_DIR"
        exit 1
    }
    echo "✓ Permissions fixed"
else
    echo "Build directory doesn't exist yet - it will be created with correct permissions"
fi

echo ""
echo "Also fixing .unikraft directory permissions..."
sudo chown -R $USER:$USER "$APP_DIR/.unikraft" 2>/dev/null || {
    echo "⚠ Could not change ownership of .unikraft"
    echo "Run manually: sudo chown -R $USER:$USER $APP_DIR/.unikraft"
}

echo ""
echo "✓ Done! You can now run: kraft build -p qemu -m x86_64"
