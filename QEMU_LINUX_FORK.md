# Running a Linux Fork in QEMU

This guide shows how to build a custom Linux kernel and run it in QEMU.

## Prerequisites

```bash
# Install QEMU and build tools
sudo apt-get update
sudo apt-get install -y qemu-system-x86 qemu-utils build-essential \
    libncurses-dev bison flex libssl-dev libelf-dev \
    git wget cpio

# Verify QEMU installation
qemu-system-x86_64 --version
```

## Step 1: Get Linux Kernel Source

### Option A: Clone Official Linux Kernel

```bash
# Clone the mainline kernel (large, ~2GB)
git clone https://github.com/torvalds/linux.git
cd linux

# Or clone a specific version
git clone --depth 1 --branch v6.1 https://github.com/torvalds/linux.git linux-6.1
cd linux-6.1
```

### Option B: Use Your Fork

```bash
# If you forked Linux on GitHub
git clone https://github.com/YOUR_USERNAME/linux.git
cd linux

# Or add your fork as a remote
git remote add fork https://github.com/YOUR_USERNAME/linux.git
git fetch fork
```

## Step 2: Configure the Kernel

### Quick Config (Recommended for QEMU)

```bash
# Use default config for x86_64
make x86_64_defconfig

# Or use a minimal config
make allnoconfig
make kvmconfig  # Adds KVM support
```

### Custom Configuration

```bash
# Interactive menu-based config
make menuconfig

# Enable these for QEMU:
# - General setup -> Kernel compression mode (XZ)
# - Device Drivers -> Block devices -> RAM block device support
# - Device Drivers -> Network device support -> Virtio network device
```

### Minimal Config for QEMU

Create a basic config file:

```bash
cat > .config << 'EOF'
CONFIG_64BIT=y
CONFIG_SMP=y
CONFIG_HOTPLUG_CPU=y
CONFIG_PREEMPT=y
CONFIG_IKCONFIG=y
CONFIG_IKCONFIG_PROC=y
CONFIG_BLK_DEV_INITRD=y
CONFIG_DEVTMPFS=y
CONFIG_DEVTMPFS_MOUNT=y
CONFIG_DRM=y
CONFIG_FB=y
CONFIG_FRAMEBUFFER_CONSOLE=y
CONFIG_SERIAL_8250=y
CONFIG_SERIAL_8250_CONSOLE=y
CONFIG_VIRTIO=y
CONFIG_VIRTIO_PCI=y
CONFIG_VIRTIO_BLK=y
CONFIG_VIRTIO_NET=y
CONFIG_9P_FS=y
CONFIG_9P_FS_POSIX_ACL=y
CONFIG_NET_9P=y
CONFIG_NET_9P_VIRTIO=y
CONFIG_EXT4_FS=y
CONFIG_EXT4_FS_POSIX_ACL=y
CONFIG_VFAT_FS=y
CONFIG_TMPFS=y
CONFIG_PROC_FS=y
CONFIG_SYSFS=y
EOF

make olddefconfig
```

## Step 3: Build the Kernel

```bash
# Build kernel (adjust -j for your CPU cores)
make -j$(nproc)

# Or specify number of jobs
make -j4

# This creates:
# - arch/x86/boot/bzImage (the kernel image)
# - vmlinux (debug symbol file)
```

**Build time:** 10-30 minutes depending on your system

## Step 4: Create Root Filesystem

### Option A: Use BusyBox (Minimal, Fast)

```bash
# Download and build BusyBox
cd ..
wget https://busybox.net/downloads/busybox-1.36.1.tar.bz2
tar xjf busybox-1.36.1.tar.bz2
cd busybox-1.36.1

# Configure BusyBox
make defconfig
make menuconfig  # Optional: customize

# Enable static linking
make menuconfig
# Settings -> Build static binary (no shared libs) = YES

# Build
make -j$(nproc)
make install

# Create root filesystem
cd _install
mkdir -p {bin,sbin,etc,proc,sys,usr/{bin,sbin},dev,tmp}
cp -a /dev/{null,console,tty,sda1} dev/ 2>/dev/null || true

# Create init script
cat > init << 'INITEOF'
#!/bin/sh
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t tmpfs tmpfs /tmp
echo "Hello from custom Linux kernel!"
echo "Kernel version: $(uname -r)"
/bin/sh
INITEOF

chmod +x init

# Create initramfs
find . | cpio -o -H newc | gzip > ../initramfs.cpio.gz
cd ../..
```

### Option B: Use Buildroot (Full System)

```bash
# Download Buildroot
wget https://buildroot.org/downloads/buildroot-2023.11.tar.xz
tar xf buildroot-2023.11.tar.xz
cd buildroot-2023.11

# Configure
make qemu_x86_64_defconfig
make menuconfig  # Optional customization

# Build (takes 30-60 minutes)
make -j$(nproc)

# Output will be in output/images/
```

### Option C: Use Existing Linux Distribution Root

```bash
# Download a minimal rootfs
wget http://dl-cdn.alpinelinux.org/alpine/v3.19/releases/x86_64/alpine-minirootfs-3.19.0-x86_64.tar.gz

# Create rootfs directory
mkdir rootfs
cd rootfs
sudo tar xzf ../alpine-minirootfs-3.19.0-x86_64.tar.gz
cd ..
```

## Step 5: Run in QEMU

### Basic QEMU Command

```bash
# Navigate to kernel directory
cd linux

# Run with BusyBox initramfs
qemu-system-x86_64 \
    -kernel arch/x86/boot/bzImage \
    -initrd ../busybox-1.36.1/initramfs.cpio.gz \
    -append "console=ttyS0" \
    -nographic
```

### With Root Filesystem Image

```bash
# Create disk image (if using Buildroot or Alpine)
qemu-img create -f qcow2 disk.qcow2 2G

# Run QEMU
qemu-system-x86_64 \
    -kernel arch/x86/boot/bzImage \
    -drive file=disk.qcow2,format=qcow2 \
    -append "root=/dev/sda rw console=ttyS0" \
    -nographic
```

### With Network Support

```bash
qemu-system-x86_64 \
    -kernel arch/x86/boot/bzImage \
    -initrd ../busybox-1.36.1/initramfs.cpio.gz \
    -append "console=ttyS0" \
    -netdev user,id=net0 \
    -device virtio-net,netdev=net0 \
    -nographic
```

### With GUI (if you have X11)

```bash
qemu-system-x86_64 \
    -kernel arch/x86/boot/bzImage \
    -initrd ../busybox-1.36.1/initramfs.cpio.gz \
    -append "console=ttyS0" \
    -netdev user,id=net0 \
    -device virtio-net,netdev=net0
    # Remove -nographic to see GUI
```

### With KVM Acceleration (Faster)

```bash
# Check if KVM is available
lsmod | grep kvm
# If not loaded: sudo modprobe kvm_intel  # or kvm_amd

qemu-system-x86_64 \
    -enable-kvm \
    -cpu host \
    -kernel arch/x86/boot/bzImage \
    -initrd ../busybox-1.36.1/initramfs.cpio.gz \
    -append "console=ttyS0" \
    -m 512M \
    -nographic
```

## Step 6: Exit QEMU

- **In QEMU console:** Press `Ctrl+A` then `X`
- **Or in shell:** Type `exit` or `poweroff`
- **From host:** `pkill qemu-system-x86_64`

## Advanced Options

### Debug with GDB

```bash
# Terminal 1: Start QEMU with GDB server
qemu-system-x86_64 \
    -kernel arch/x86/boot/bzImage \
    -initrd ../busybox-1.36.1/initramfs.cpio.gz \
    -append "console=ttyS0 nokaslr" \
    -s -S \
    -nographic

# Terminal 2: Connect GDB
gdb vmlinux
(gdb) target remote :1234
(gdb) break start_kernel
(gdb) continue
```

### Mount Host Directory

```bash
# Create 9p filesystem on host
mkdir -p /tmp/qemu-share

# Run QEMU with 9p support
qemu-system-x86_64 \
    -kernel arch/x86/boot/bzImage \
    -initrd ../busybox-1.36.1/initramfs.cpio.gz \
    -append "console=ttyS0" \
    -fsdev local,id=fsdev0,path=/tmp/qemu-share,security_model=passthrough \
    -device virtio-9p-pci,id=fs0,fsdev=fsdev0,mount_tag=hostshare \
    -nographic

# In guest, mount:
# mount -t 9p -o trans=virtio hostshare /mnt
```

## Quick Start Script

Create `run_qemu.sh`:

```bash
#!/bin/bash
KERNEL_DIR="linux"
INITRD="../busybox-1.36.1/initramfs.cpio.gz"

cd "$KERNEL_DIR" || exit 1

qemu-system-x86_64 \
    -enable-kvm \
    -cpu host \
    -kernel arch/x86/boot/bzImage \
    -initrd "$INITRD" \
    -append "console=ttyS0" \
    -m 512M \
    -nographic \
    "$@"
```

Make it executable:
```bash
chmod +x run_qemu.sh
./run_qemu.sh
```

## Troubleshooting

### Kernel Panic: "VFS: Unable to mount root fs"

- Check initramfs is properly created
- Verify kernel has initramfs support enabled
- Try: `-append "rdinit=/bin/sh"`

### QEMU hangs or is slow

- Enable KVM: `-enable-kvm -cpu host`
- Increase memory: `-m 1G`
- Check CPU flags: `cat /proc/cpuinfo | grep flags`

### No network

- Add network device: `-netdev user,id=net0 -device virtio-net,netdev=net0`
- Enable network in kernel config: `CONFIG_VIRTIO_NET=y`

### Can't see output

- Remove `-nographic` for GUI
- Or use: `-serial stdio` instead of `-nographic`

## Resources

- **Linux Kernel:** https://www.kernel.org/
- **QEMU Documentation:** https://www.qemu.org/documentation/
- **Buildroot:** https://buildroot.org/
- **BusyBox:** https://busybox.net/


