#!/bin/bash
#
# WARNING: This script creates a bootable USB image with MiniKraft
# Booting experimental kernels on physical hardware can be DANGEROUS.
# Use at your own risk on test hardware only!
#
# This script creates a UEFI bootable USB image using GRUB EFI as the bootloader
#

set -e

KERNEL_IMG="build/minikraft.img"
USB_IMG="build/minikraft_usb.img"
USB_SIZE_MB=64
MOUNT_POINT="/tmp/minikraft_usb_mount"

# Check if kernel exists
if [ ! -f "$KERNEL_IMG" ]; then
    echo "Error: Kernel image not found at $KERNEL_IMG"
    echo "Please build MiniKraft first: python3 build.py build"
    exit 1
fi

# Check for required tools
echo "Checking dependencies..."
MISSING_DEPS=()

# Find grub-install command (check common locations)
GRUB_INSTALL=""
for path in /usr/sbin/grub-install /usr/bin/grub-install $(command -v grub-install); do
    if [ -n "$path" ] && [ -x "$path" ]; then
        GRUB_INSTALL="$path"
        break
    fi
done

if [ -z "$GRUB_INSTALL" ]; then
    echo "Error: grub-install not found"
    echo ""
    echo "On Pop!_OS/Ubuntu, install GRUB EFI packages:"
    echo "  sudo apt-get install grub-efi-amd64-bin"
    echo ""
    echo "Or if grub-install is in /usr/sbin, ensure it's in PATH:"
    echo "  export PATH=\$PATH:/usr/sbin"
    exit 1
fi

# Check for EFI GRUB modules
if [ ! -d "/usr/lib/grub/x86_64-efi" ]; then
    echo "Error: GRUB EFI modules not found"
    echo "Install with: sudo apt-get install grub-efi-amd64-bin"
    exit 1
fi

if ! command -v parted &> /dev/null; then
    MISSING_DEPS+=("parted")
fi

if ! command -v mkfs.fat &> /dev/null && ! command -v mkfs.vfat &> /dev/null; then
    MISSING_DEPS+=("dosfstools")
fi

if [ ${#MISSING_DEPS[@]} -gt 0 ]; then
    echo "Error: Missing required dependencies:"
    echo "  ${MISSING_DEPS[*]}"
    echo ""
    echo "Install them with:"
    echo "  sudo apt-get install ${MISSING_DEPS[*]}"
    exit 1
fi

echo "Found grub-install: $GRUB_INSTALL"

# Set mkfs.fat command (some systems use mkfs.vfat)
if command -v mkfs.fat &> /dev/null; then
    MKFS_FAT="mkfs.fat"
elif command -v mkfs.vfat &> /dev/null; then
    MKFS_FAT="mkfs.vfat"
fi

echo "Creating bootable USB image..."
echo "WARNING: This will create a bootable image. Only use on test hardware!"

# Remove old image if it exists
rm -f "$USB_IMG"

# Create disk image file
echo "Creating ${USB_SIZE_MB}MB disk image..."
dd if=/dev/zero of="$USB_IMG" bs=1M count=$USB_SIZE_MB

# Create GPT partition table with EFI System Partition
echo "Creating GPT partition table with EFI System Partition..."
parted -s "$USB_IMG" mklabel gpt
parted -s "$USB_IMG" mkpart primary fat32 1MiB 100%
parted -s "$USB_IMG" set 1 esp on

# Setup loop device
echo "Setting up loop device..."
LOOPDEV=$(sudo losetup -f --show "$USB_IMG")
PARTITION=""
USE_KPARTX=false

# Try to create partition device using kpartx (most reliable)
if command -v kpartx &> /dev/null; then
    echo "Trying kpartx to create partition devices..."
    sudo kpartx -av "$LOOPDEV"
    sleep 1
    # Find the partition device (usually /dev/mapper/loopXp1)
    LOOP_NAME=$(basename "$LOOPDEV")
    MAPPER_PART="/dev/mapper/${LOOP_NAME}p1"
    if [ -b "$MAPPER_PART" ]; then
        PARTITION="$MAPPER_PART"
        USE_KPARTX=true
        echo "Found partition device via kpartx: $PARTITION"
    else
        # Clean up if it didn't work
        sudo kpartx -d "$LOOPDEV" 2>/dev/null || true
    fi
fi

# If kpartx didn't work, try losetup -P
if [ -z "$PARTITION" ] || [ ! -b "$PARTITION" ]; then
    echo "Trying losetup -P..."
    sudo losetup -d "$LOOPDEV"
    LOOPDEV=$(sudo losetup -f --show -P "$USB_IMG")
    PARTITION="${LOOPDEV}p1"
    sleep 1
    if [ ! -b "$PARTITION" ]; then
        echo "losetup -P didn't create partition device, trying partprobe..."
        sudo partprobe "$LOOPDEV"
        sleep 1
    fi
fi

# Final fallback: offset-based approach
if [ ! -b "$PARTITION" ]; then
    echo "Using offset-based approach..."
    # Keep LOOPDEV for grub-install, create separate device for partition
    PARTITION=$(sudo losetup -f --show -o 1048576 "$USB_IMG")
    echo "Created partition device: $PARTITION"
fi

# Create FAT32 filesystem
echo "Creating FAT32 filesystem..."
sudo "$MKFS_FAT" -F 32 -n "MINIKRAFT" "$PARTITION"

# Mount the filesystem
mkdir -p "$MOUNT_POINT"
sudo mount "$PARTITION" "$MOUNT_POINT"

# Install GRUB EFI
echo "Installing GRUB EFI..."
sudo "$GRUB_INSTALL" --target=x86_64-efi --removable --boot-directory="$MOUNT_POINT/boot" --efi-directory="$MOUNT_POINT" --modules="multiboot part_gpt fat serial terminal all_video"

# Create GRUB configuration
echo "Creating GRUB configuration..."
sudo mkdir -p "$MOUNT_POINT/boot/grub"

sudo tee "$MOUNT_POINT/boot/grub/grub.cfg" > /dev/null <<EOF
set timeout=5
set default=0

# Load video modules for EFI console support
insmod all_video
insmod serial
insmod terminal

# Enable console output
terminal_output console
terminal_input console

menuentry "MiniKraft" {
    search --file --set=root /boot/minikraft.img
    # Load the multiboot kernel
    multiboot /boot/minikraft.img
    boot
}
EOF

# Copy kernel to filesystem
echo "Copying kernel..."
sudo cp "$KERNEL_IMG" "$MOUNT_POINT/boot/minikraft.img"

# Verify kernel was copied
if [ ! -f "$MOUNT_POINT/boot/minikraft.img" ]; then
    echo "Error: Failed to copy kernel to USB image"
    exit 1
fi
echo "Kernel copied: $(sudo ls -lh "$MOUNT_POINT/boot/minikraft.img" | awk '{print $5}')"

# Unmount and cleanup
echo "Cleaning up..."

# Unmount the filesystem
if mountpoint -q "$MOUNT_POINT" 2>/dev/null; then
    echo "Unmounting filesystem..."
    if ! sudo umount "$MOUNT_POINT" 2>/dev/null; then
        echo "Warning: Normal unmount failed, trying lazy unmount..."
        sudo umount -l "$MOUNT_POINT" 2>/dev/null || true
        sleep 1
    fi
fi

# Cleanup partition device
if [ "$USE_KPARTX" = true ]; then
    # kpartx device - remove mapping
    echo "Removing kpartx mappings..."
    sudo kpartx -d "$LOOPDEV" 2>/dev/null || true
elif [ "$PARTITION" != "${LOOPDEV}p1" ] && [ -n "$PARTITION" ]; then
    # Offset-based loop device - detach it
    echo "Detaching partition loop device..."
    sudo losetup -d "$PARTITION" 2>/dev/null || true
fi

# Detach main loop device
echo "Detaching loop device..."
sudo losetup -d "$LOOPDEV" 2>/dev/null || true

# Remove mount point (only if not mounted)
if mountpoint -q "$MOUNT_POINT" 2>/dev/null; then
    echo "Warning: Mount point still mounted, skipping rmdir"
else
    rmdir "$MOUNT_POINT" 2>/dev/null || true
fi

echo ""
echo "✓ Bootable USB image created: $USB_IMG"
echo ""
echo "To write to a USB drive:"
echo "  sudo dd if=$USB_IMG of=/dev/sdX bs=4M status=progress oflag=sync"
echo ""
echo "WARNING: Replace /dev/sdX with your actual USB device (e.g., /dev/sdb)"
echo "         Use 'lsblk' or 'sudo fdisk -l' to find the correct device"
echo "         Make absolutely sure you have the right device - this will ERASE it!"
echo ""
echo "DANGER: Booting experimental kernels on real hardware can:"
echo "  - Crash or hang your system"
echo "  - Potentially damage hardware (unlikely but possible)"
echo "  - Corrupt data if it accesses storage incorrectly"
echo "  - Not work on many systems due to hardware incompatibilities"
echo ""
echo "RECOMMENDED: Use QEMU instead: python3 build.py"

