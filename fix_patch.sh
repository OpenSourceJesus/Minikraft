#!/bin/bash
# Fix the failing lwip patch by renaming it so it's skipped (changes already applied)

PATCH_FILE="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches/0002-Don-t-provide-file-status-flags-when-we-have-a-libc.patch"
PATCH_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches"

if [ ! -f "$PATCH_FILE" ]; then
    echo "Error: Patch file not found at $PATCH_FILE"
    exit 1
fi

# Backup and rename the patch file so it's not applied
# Unikraft applies patches in sorted order, so renaming it will skip it
sudo mv "$PATCH_FILE" "${PATCH_FILE}.skip"

echo "Patch file has been renamed to skip it (changes are already in source)."
echo "Renamed to: ${PATCH_FILE}.skip"
echo ""
echo "You need to clean the build directory:"
echo "  cd /home/gileadcosman/pythonlinux/unikraft-echo-server"
echo "  rm -rf .unikraft/build"
echo ""
echo "Then retry your build command."
echo ""
echo "To restore the patch later, run:"
echo "  sudo mv ${PATCH_FILE}.skip $PATCH_FILE"
