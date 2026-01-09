#!/bin/bash
#
# Generate a QEMU config file from command-line arguments
# Usage: ./generate_qemu_config.sh output.cfg [qemu-options]
#
# Example:
#   ./generate_qemu_config.sh my-config.cfg \
#       -enable-kvm -cpu host -m 1G \
#       -netdev user,id=mynet0,hostfwd=udp::8080-:8080 \
#       -device virtio-net-pci,netdev=mynet0
#

set -e

if [ $# -lt 1 ]; then
    echo "Usage: $0 <output-config-file> [qemu-options]"
    echo ""
    echo "Example:"
    echo "  $0 my-config.cfg -enable-kvm -cpu host -m 1G \\"
    echo "      -netdev user,id=mynet0,hostfwd=udp::8080-:8080 \\"
    echo "      -device virtio-net-pci,netdev=mynet0"
    exit 1
fi

OUTPUT_FILE="$1"
shift  # Remove output file from arguments

# Create a dummy kernel path that won't be used
# QEMU needs -kernel to write config, but we'll remove it from the generated config
DUMMY_KERNEL="/tmp/dummy-kernel"

# Create a minimal dummy kernel file (just an empty file)
touch "$DUMMY_KERNEL"

# Build the QEMU command with -writeconfig
QEMU_CMD=("qemu-system-x86_64" "-writeconfig" "$OUTPUT_FILE" "-kernel" "$DUMMY_KERNEL" "$@")

echo "Generating QEMU config file: $OUTPUT_FILE"
echo "Command: ${QEMU_CMD[*]}"
echo ""

# Run QEMU to generate config (it will fail because of dummy kernel, but config will be written)
"${QEMU_CMD[@]}" 2>/dev/null || true

# Clean up dummy kernel
rm -f "$DUMMY_KERNEL"

# Remove -kernel line from generated config (it's not useful)
if [ -f "$OUTPUT_FILE" ]; then
    # Remove kernel line and any empty lines it creates
    sed -i '/^\[.*kernel.*\]/d' "$OUTPUT_FILE"
    sed -i '/^  file = /d' "$OUTPUT_FILE"
    echo "✓ Config file generated: $OUTPUT_FILE"
    echo ""
    echo "Note: -kernel, -initrd, and -append options cannot be in config files."
    echo "You'll need to pass them on the command line when using this config."
    echo ""
    echo "Usage example:"
    echo "  qemu-system-x86_64 -readconfig $OUTPUT_FILE \\"
    echo "      -kernel bzImage \\"
    echo "      -initrd initramfs.cpio.gz \\"
    echo "      -append 'console=ttyS0'"
else
    echo "Error: Failed to generate config file"
    exit 1
fi
