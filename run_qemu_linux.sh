#!/bin/bash
#
# Quick script to run a custom Linux kernel in QEMU
# Usage: ./run_qemu_linux.sh [kernel_path] [initrd_path]
#

set -e

# Default paths (adjust as needed)
KERNEL_PATH="${1:-linux/arch/x86/boot/bzImage}"
INITRD_PATH="${2:-busybox-1.36.1/initramfs.cpio.gz}"

# Check if kernel exists
if [ ! -f "$KERNEL_PATH" ]; then
    echo "Error: Kernel not found at $KERNEL_PATH"
    echo "Build the kernel first: cd linux && make -j\$(nproc)"
    exit 1
fi

# Check if initrd exists (optional)
INITRD_ARGS=""
if [ -f "$INITRD_PATH" ]; then
    INITRD_ARGS="-initrd $INITRD_PATH"
    echo "Using initrd: $INITRD_PATH"
else
    echo "Warning: Initrd not found at $INITRD_PATH (optional)"
fi

echo "Starting QEMU with kernel: $KERNEL_PATH"
echo "Press Ctrl+A then X to exit QEMU"
echo ""

# Check for KVM support
KVM_ARGS=""
if [ -c /dev/kvm ] && [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
    KVM_ARGS="-enable-kvm -cpu host"
    echo "KVM acceleration enabled"
else
    echo "KVM not available, running in TCG mode (slower)"
fi

# Run QEMU
qemu-system-x86_64 \
    $KVM_ARGS \
    -kernel "$KERNEL_PATH" \
    $INITRD_ARGS \
    -append "console=ttyS0" \
    -m 512M \
    -nographic \
    "$@"


