#!/bin/bash
# Fix failing lwip patches by skipping ones that are already applied

PATCH_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches"

echo "Checking lwip patches for ones that are already applied..."

# List of patches that are failing because they're already applied
PATCHES_TO_SKIP=(
    "0001-timeval-for-socket-c.patch"
    "0002-Don-t-provide-file-status-flags-when-we-have-a-libc.patch"
)

for patch_file in "${PATCHES_TO_SKIP[@]}"; do
    full_path="${PATCH_DIR}/${patch_file}"
    
    if [ -f "$full_path" ]; then
        echo "Skipping patch: $patch_file (already applied in source)"
        sudo mv "$full_path" "${full_path}.skip" 2>/dev/null || {
            echo "  Warning: Could not rename $patch_file (may need sudo)"
        }
    elif [ -f "${full_path}.skip" ]; then
        echo "  Patch $patch_file already skipped"
    fi
done

echo ""
echo "Done! Skipped patches that are already applied."
echo ""
echo "You need to clean the build directory:"
echo "  cd /home/gileadcosman/pythonlinux/unikraft-echo-server"
echo "  rm -rf .unikraft/build"
echo ""
echo "Then retry your build command."
echo ""
echo "To restore skipped patches later:"
echo "  cd $PATCH_DIR"
echo "  sudo mv *.skip ."
