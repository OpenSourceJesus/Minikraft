#!/bin/bash
# Delete skipped patch files since changes are already in source
# The wildcard pattern in Makefile matches .skip files too, so we need to delete them

PATCH_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches"

PATCHES_TO_DELETE=(
    "0001-timeval-for-socket-c.patch.skip"
    "0002-Don-t-provide-file-status-flags-when-we-have-a-libc.patch.skip"
)

echo "Deleting skipped patch files (changes are already in source code)..."

for patch_file in "${PATCHES_TO_DELETE[@]}"; do
    full_path="${PATCH_DIR}/${patch_file}"
    if [ -f "$full_path" ]; then
        echo "  Deleting: $patch_file"
        sudo rm -f "$full_path" 2>/dev/null || {
            echo "    Warning: Could not delete (may need sudo password)"
            echo "    Run manually: sudo rm -f '$full_path'"
        }
    else
        echo "  Already deleted: $patch_file"
    fi
done

echo ""
echo "✓ Done! Patches deleted."
echo ""
echo "Now clean the build directory and rebuild:"
echo "  rm -rf /home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build"
echo ""
echo "Then retry your build command."
