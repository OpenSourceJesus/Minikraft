#!/bin/bash

# Inspect the initramfs to verify contents

INITRAMFS="initramfs.cpio.gz"

if [ ! -f "$INITRAMFS" ]; then
    echo "Error: $INITRAMFS not found"
    exit 1
fi

echo "=== Inspecting $INITRAMFS ==="
echo ""

echo "Files in initramfs:"
gunzip -c "$INITRAMFS" | cpio -itv 2>/dev/null | head -20

echo ""
echo "Checking for required files:"
gunzip -c "$INITRAMFS" | cpio -it 2>/dev/null | grep -E "(^init$|^server_bin$)"

echo ""
echo "File permissions and sizes:"
gunzip -c "$INITRAMFS" | cpio -itv 2>/dev/null | grep -E "(^init$|^server_bin$)"
