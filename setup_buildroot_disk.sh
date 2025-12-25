#!/bin/bash
#
# Setup Buildroot disk image for QEMU
# Usage: ./setup_buildroot_disk.sh [buildroot_dir] [disk_image] [size]
#

set -e

BUILDROOT_DIR="${1:-buildroot-2023.11}"
DISK_IMAGE="${2:-disk.qcow2}"
DISK_SIZE="${3:-2G}"

echo "=========================================="
echo "Buildroot Disk Image Setup"
echo "=========================================="
echo "Buildroot dir: $BUILDROOT_DIR"
echo "Disk image: $DISK_IMAGE"
echo "Disk size: $DISK_SIZE"
echo ""

# Check if Buildroot output exists
if [ ! -d "$BUILDROOT_DIR/output/images" ]; then
    echo "Error: Buildroot output directory not found: $BUILDROOT_DIR/output/images"
    echo "Make sure you've built Buildroot first: cd $BUILDROOT_DIR && make"
    exit 1
fi

echo "Checking for rootfs files..."
ls -lh "$BUILDROOT_DIR/output/images/" | grep -E "(rootfs|ext)" || true
echo ""

# Method 1: rootfs.ext2 or rootfs.ext4 (easiest)
if [ -f "$BUILDROOT_DIR/output/images/rootfs.ext2" ]; then
    echo "✓ Found rootfs.ext2"
    echo "Copying to $DISK_IMAGE..."
    cp "$BUILDROOT_DIR/output/images/rootfs.ext2" "$DISK_IMAGE"
    echo "Resizing to $DISK_SIZE..."
    qemu-img resize "$DISK_IMAGE" "$DISK_SIZE"
    echo ""
    echo "✓ Done! Disk image ready at $DISK_IMAGE"
    echo ""
    echo "Run QEMU with:"
    echo "  qemu-system-x86_64 -kernel linux/arch/x86/boot/bzImage \\"
    echo "    -drive file=$DISK_IMAGE,format=qcow2 \\"
    echo "    -append \"root=/dev/sda rw console=ttyS0\" -nographic"
    exit 0
    
elif [ -f "$BUILDROOT_DIR/output/images/rootfs.ext4" ]; then
    echo "✓ Found rootfs.ext4"
    echo "Copying to $DISK_IMAGE..."
    cp "$BUILDROOT_DIR/output/images/rootfs.ext4" "$DISK_IMAGE"
    echo "Resizing to $DISK_SIZE..."
    qemu-img resize "$DISK_IMAGE" "$DISK_SIZE"
    echo ""
    echo "✓ Done! Disk image ready at $DISK_IMAGE"
    echo ""
    echo "Run QEMU with:"
    echo "  qemu-system-x86_64 -kernel linux/arch/x86/boot/bzImage \\"
    echo "    -drive file=$DISK_IMAGE,format=qcow2 \\"
    echo "    -append \"root=/dev/sda rw console=ttyS0\" -nographic"
    exit 0
fi

# Method 2: rootfs.tar with guestfish
if [ -f "$BUILDROOT_DIR/output/images/rootfs.tar" ]; then
    echo "✓ Found rootfs.tar"
    
    if ! command -v guestfish &> /dev/null; then
        echo ""
        echo "Error: guestfish not found"
        echo "Install with: sudo apt-get install libguestfs-tools"
        echo ""
        echo "Or use manual method:"
        echo "  1. qemu-img create -f qcow2 $DISK_IMAGE $DISK_SIZE"
        echo "  2. mkfs.ext4 -F $DISK_IMAGE"
        echo "  3. sudo mount -o loop $DISK_IMAGE /mnt"
        echo "  4. sudo tar xf $BUILDROOT_DIR/output/images/rootfs.tar -C /mnt"
        echo "  5. sudo umount /mnt"
        exit 1
    fi
    
    echo "Creating disk image..."
    qemu-img create -f qcow2 "$DISK_IMAGE" "$DISK_SIZE"
    
    echo "Installing rootfs using guestfish (requires sudo)..."
    sudo guestfish -a "$DISK_IMAGE" <<EOF
run
part-init /dev/sda mbr
part-add /dev/sda primary 2048 -1
mkfs ext4 /dev/sda1
mount /dev/sda1 /
tar-in "$BUILDROOT_DIR/output/images/rootfs.tar" / compress:gzip
EOF
    
    echo ""
    echo "✓ Done! Disk image ready at $DISK_IMAGE"
    echo ""
    echo "Run QEMU with:"
    echo "  qemu-system-x86_64 -kernel linux/arch/x86/boot/bzImage \\"
    echo "    -drive file=$DISK_IMAGE,format=qcow2 \\"
    echo "    -append \"root=/dev/sda1 rw console=ttyS0\" -nographic"
    exit 0
fi

# No rootfs found
echo "Error: No rootfs file found in $BUILDROOT_DIR/output/images/"
echo ""
echo "Available files:"
ls -lh "$BUILDROOT_DIR/output/images/" 2>/dev/null || echo "Directory not found"
echo ""
echo "Make sure Buildroot completed successfully:"
echo "  cd $BUILDROOT_DIR && make"
exit 1

