#!/bin/bash
#
# Quick script to run a custom Linux kernel in QEMU
# Usage: ./run_qemu_linux.sh [kernel_path] [initrd_path] [--config CONFIG_FILE]
#        ./run_qemu_linux.sh --config qemu-config-example.cfg -kernel bzImage -initrd initramfs.cpio.gz
#

set -e

# Parse arguments
CONFIG_FILE=""
KERNEL_PATH=""
INITRD_PATH=""
EXTRA_ARGS=()

while [[ $# -gt 0 ]]; do
    case $1 in
        --config)
            CONFIG_FILE="$2"
            shift 2
            ;;
        *)
            if [[ -z "$KERNEL_PATH" ]]; then
                KERNEL_PATH="$1"
            elif [[ -z "$INITRD_PATH" ]]; then
                INITRD_PATH="$1"
            else
                EXTRA_ARGS+=("$1")
            fi
            shift
            ;;
    esac
done

# Default paths if not provided
KERNEL_PATH="${KERNEL_PATH:-linux/arch/x86/boot/bzImage}"
INITRD_PATH="${INITRD_PATH:-busybox-1.36.1/initramfs.cpio.gz}"

# If using config file, load it and skip some defaults
if [[ -n "$CONFIG_FILE" ]]; then
    if [[ ! -f "$CONFIG_FILE" ]]; then
        echo "Error: Config file not found: $CONFIG_FILE"
        exit 1
    fi
    echo "Using QEMU config file: $CONFIG_FILE"
    CONFIG_ARG="-readconfig $CONFIG_FILE"
else
    CONFIG_ARG=""
fi

# Check if kernel exists (only if not using config-only mode)
if [[ -z "$CONFIG_FILE" || -n "$KERNEL_PATH" ]]; then
    if [[ ! -f "$KERNEL_PATH" ]]; then
        echo "Error: Kernel not found at $KERNEL_PATH"
        echo "Build the kernel first: cd linux && make -j\$(nproc)"
        exit 1
    fi
fi

# Check if initrd exists (optional)
INITRD_ARGS=""
if [[ -n "$INITRD_PATH" && -f "$INITRD_PATH" ]]; then
    INITRD_ARGS="-initrd $INITRD_PATH"
    echo "Using initrd: $INITRD_PATH"
elif [[ -n "$INITRD_PATH" && ! -f "$INITRD_PATH" ]]; then
    echo "Warning: Initrd not found at $INITRD_PATH (optional)"
fi

echo "Starting QEMU with kernel: $KERNEL_PATH"
echo "Press Ctrl+A then X to exit QEMU"
echo ""

# Build QEMU command
QEMU_CMD=("qemu-system-x86_64")

# Add config file if specified
if [[ -n "$CONFIG_ARG" ]]; then
    QEMU_CMD+=("-readconfig" "$CONFIG_FILE")
    # When using config file, don't add defaults that might conflict
    # Config file should handle memory, cpu, machine type, etc.
else
    # Check for KVM support (only if not using config file)
    if [ -c /dev/kvm ] && [ -r /dev/kvm ] && [ -w /dev/kvm ]; then
        QEMU_CMD+=("-enable-kvm" "-cpu" "host")
        echo "KVM acceleration enabled"
    else
        echo "KVM not available, running in TCG mode (slower)"
    fi
    
    # Add defaults
    QEMU_CMD+=("-m" "512M" "-nographic")
fi

# Add kernel, initrd, and append (not typically in config files)
if [[ -n "$KERNEL_PATH" && -f "$KERNEL_PATH" ]]; then
    QEMU_CMD+=("-kernel" "$KERNEL_PATH")
fi

if [[ -n "$INITRD_ARGS" ]]; then
    QEMU_CMD+=($INITRD_ARGS)
fi

# Append kernel command line (not in config files)
if [[ -z "$CONFIG_FILE" ]]; then
    QEMU_CMD+=("-append" "console=ttyS0")
fi

# Add any extra arguments passed
QEMU_CMD+=("${EXTRA_ARGS[@]}")

# Run QEMU
echo "Command: ${QEMU_CMD[*]}"
echo ""
"${QEMU_CMD[@]}"


