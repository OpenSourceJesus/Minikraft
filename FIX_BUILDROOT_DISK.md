# Fixing Buildroot Disk Image Setup

## The Problem

You created an empty disk image but didn't install the Buildroot root filesystem onto it. The kernel boots but can't find a filesystem to mount.

## Solution: Install Buildroot Rootfs onto Disk

Buildroot creates several output files. You need to install the root filesystem onto your disk image.

### Step 1: Find Buildroot Output

Buildroot typically creates files in `output/images/`:

```bash
# Navigate to your Buildroot directory
cd buildroot-2023.11  # or whatever version you have

# Check what was created
ls -lh output/images/
```

You should see files like:
- `rootfs.ext2` or `rootfs.ext4` - Root filesystem image
- `rootfs.tar` - Root filesystem as tar archive
- `bzImage` or `Image` - Kernel (if Buildroot built it)
- `rootfs.cpio` - Initramfs version

### Step 2: Install Rootfs onto Disk Image

#### Option A: Using rootfs.ext2/ext4 (Easiest)

If Buildroot created `rootfs.ext2` or `rootfs.ext4`:

```bash
# Copy the rootfs image to your disk
cp output/images/rootfs.ext2 disk.qcow2

# Or if it's ext4
cp output/images/rootfs.ext4 disk.qcow2

# Resize if needed (make it 2GB)
qemu-img resize disk.qcow2 2G
```

#### Option B: Using rootfs.tar (More Flexible)

If you only have `rootfs.tar`:

```bash
# Create a new disk image
qemu-img create -f qcow2 disk.qcow2 2G

# Format it
mkfs.ext4 -F disk.qcow2

# Mount it
sudo mkdir -p /mnt/qemu-disk
sudo mount -o loop disk.qcow2 /mnt/qemu-disk

# Extract rootfs
cd /mnt/qemu-disk
sudo tar xf /path/to/buildroot/output/images/rootfs.tar

# Unmount
cd ~
sudo umount /mnt/qemu-disk
```

#### Option C: Using guestfish (Recommended for qcow2)

```bash
# Install guestfish if needed
sudo apt-get install libguestfs-tools

# Create and format disk
qemu-img create -f qcow2 disk.qcow2 2G

# Copy rootfs into disk
sudo guestfish -a disk.qcow2 <<EOF
run
part-init /dev/sda mbr
part-add /dev/sda primary 2048 -1
mkfs ext4 /dev/sda1
mount /dev/sda1 /
tar-in /path/to/buildroot/output/images/rootfs.tar / compress:gzip
EOF
```

#### Option D: Using qemu-nbd (Advanced)

```bash
# Load NBD module
sudo modprobe nbd max_part=8

# Connect disk to NBD
sudo qemu-nbd --connect=/dev/nbd0 disk.qcow2

# Partition and format
sudo parted /dev/nbd0 --script mklabel msdos mkpart primary ext4 1MiB 100%
sudo mkfs.ext4 /dev/nbd0p1

# Mount and extract
sudo mkdir -p /mnt/qemu-disk
sudo mount /dev/nbd0p1 /mnt/qemu-disk
sudo tar xf /path/to/buildroot/output/images/rootfs.tar -C /mnt/qemu-disk

# Cleanup
sudo umount /mnt/qemu-disk
sudo qemu-nbd --disconnect /dev/nbd0
```

### Step 3: Update QEMU Command

After installing the rootfs, your QEMU command should work:

```bash
qemu-system-x86_64 \
    -kernel linux/arch/x86/boot/bzImage \
    -drive file=disk.qcow2,format=qcow2 \
    -append "root=/dev/sda rw console=ttyS0" \
    -nographic
```

If you partitioned the disk, use:

```bash
qemu-system-x86_64 \
    -kernel linux/arch/x86/boot/bzImage \
    -drive file=disk.qcow2,format=qcow2 \
    -append "root=/dev/sda1 rw console=ttyS0" \
    -nographic
```

## Quick Fix Script

Create `setup_buildroot_disk.sh`:

```bash
#!/bin/bash
set -e

BUILDROOT_DIR="${1:-buildroot-2023.11}"
DISK_IMAGE="${2:-disk.qcow2}"
DISK_SIZE="${3:-2G}"

echo "Setting up Buildroot disk image..."

# Check for rootfs files
if [ -f "$BUILDROOT_DIR/output/images/rootfs.ext2" ]; then
    echo "Found rootfs.ext2, copying..."
    cp "$BUILDROOT_DIR/output/images/rootfs.ext2" "$DISK_IMAGE"
    qemu-img resize "$DISK_IMAGE" "$DISK_SIZE"
    echo "Done! Disk image ready."
    
elif [ -f "$BUILDROOT_DIR/output/images/rootfs.ext4" ]; then
    echo "Found rootfs.ext4, copying..."
    cp "$BUILDROOT_DIR/output/images/rootfs.ext4" "$DISK_IMAGE"
    qemu-img resize "$DISK_IMAGE" "$DISK_SIZE"
    echo "Done! Disk image ready."
    
elif [ -f "$BUILDROOT_DIR/output/images/rootfs.tar" ]; then
    echo "Found rootfs.tar, installing..."
    qemu-img create -f qcow2 "$DISK_IMAGE" "$DISK_SIZE"
    
    # Use guestfish if available
    if command -v guestfish &> /dev/null; then
        echo "Using guestfish..."
        sudo guestfish -a "$DISK_IMAGE" <<EOF
run
part-init /dev/sda mbr
part-add /dev/sda primary 2048 -1
mkfs ext4 /dev/sda1
mount /dev/sda1 /
tar-in "$BUILDROOT_DIR/output/images/rootfs.tar" / compress:gzip
EOF
        echo "Done! Disk image ready."
    else
        echo "guestfish not found. Install with: sudo apt-get install libguestfs-tools"
        echo "Or use the manual method in the guide."
        exit 1
    fi
else
    echo "Error: No rootfs found in $BUILDROOT_DIR/output/images/"
    echo "Available files:"
    ls -lh "$BUILDROOT_DIR/output/images/" 2>/dev/null || echo "Directory not found"
    exit 1
fi
```

Make it executable:
```bash
chmod +x setup_buildroot_disk.sh
./setup_buildroot_disk.sh
```

## Alternative: Use Buildroot's Complete Image

Buildroot can also create a complete disk image with kernel and rootfs. Reconfigure Buildroot:

```bash
cd buildroot-2023.11
make menuconfig
```

Enable:
- **Target options** → **Filesystem images** → **ext2/3/4 root filesystem**
- **Filesystem images** → **ext2/3/4 variant** → **ext4**
- **Kernel** → Build your kernel or use external

Then rebuild:
```bash
make
```

This will create a complete bootable image in `output/images/`.

## Verify Disk Contents

After setup, verify the disk has content:

```bash
# Using guestfish
sudo guestfish -a disk.qcow2 -i ls /

# Or mount and check
sudo mkdir -p /mnt/check
sudo mount -o loop disk.qcow2 /mnt/check
ls /mnt/check
sudo umount /mnt/check
```

## Troubleshooting

### "No space left on device"
- Increase disk size: `qemu-img resize disk.qcow2 4G`

### "Permission denied"
- Use `sudo` for mounting operations

### "Invalid argument" when mounting
- Make sure disk is formatted: `mkfs.ext4 disk.qcow2`

### Still getting kernel panic
- Check kernel has ext4 support: `grep CONFIG_EXT4_FS .config`
- Try `root=/dev/sda1` instead of `root=/dev/sda`
- Check kernel command line: `dmesg | grep "Kernel command line"`

