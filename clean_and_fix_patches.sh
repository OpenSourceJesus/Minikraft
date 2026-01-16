#!/bin/bash
# Clean build cache and verify patches are skipped

PATCH_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches"
BUILD_DIR="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build"

echo "Checking and fixing lwip patches..."

# Ensure patches are skipped
PATCHES_TO_SKIP=(
    "0001-timeval-for-socket-c.patch"
    "0002-Don-t-provide-file-status-flags-when-we-have-a-libc.patch"
)

for patch_file in "${PATCHES_TO_SKIP[@]}"; do
    full_path="${PATCH_DIR}/${patch_file}"
    
    if [ -f "$full_path" ] && [ ! -f "${full_path}.skip" ]; then
        echo "Renaming $patch_file to skip it..."
        # Note: This will require sudo, but we'll just report it
        echo "  Run: sudo mv '$full_path' '${full_path}.skip'"
    elif [ -f "${full_path}.skip" ]; then
        echo "  ✓ $patch_file is already skipped"
    fi
done

echo ""
echo "To force reapply patches, remove the .patched marker:"
if [ -f "${BUILD_DIR}/liblwip/.patched" ]; then
    echo "  Found: ${BUILD_DIR}/liblwip/.patched"
    echo "  Run: rm ${BUILD_DIR}/liblwip/.patched"
else
    echo "  No .patched marker found (patches will be reapplied on next build)"
fi

echo ""
echo "For a clean rebuild, remove the entire build directory:"
echo "  rm -rf ${BUILD_DIR}"
