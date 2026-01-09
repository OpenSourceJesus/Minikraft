# Using Configuration Files with QEMU

QEMU supports configuration files to manage complex setups and avoid long command lines. This guide shows you how to use them.

## Quick Start

### Method 1: Generate Config from Command Line

Generate a config file from your current QEMU command:

```bash
qemu-system-x86_64 \
    -enable-kvm \
    -cpu host \
    -m 1G \
    -netdev user,id=mynet0,hostfwd=udp::8080-:8080 \
    -device virtio-net-pci,netdev=mynet0 \
    -writeconfig qemu-config.cfg
```

This creates `qemu-config.cfg` with your current settings.

### Method 2: Create Config Manually

Edit `qemu-config-example.cfg` or `qemu-config-user.cfg` to customize your setup.

### Method 3: Use Config File

```bash
# With config file + kernel options
qemu-system-x86_64 \
    -readconfig qemu-config-example.cfg \
    -kernel linux/arch/x86/boot/bzImage \
    -initrd busybox-1.36.1/initramfs.cpio.gz \
    -append "console=ttyS0"
```

Or use the updated script:

```bash
./run_qemu_linux.sh --config qemu-config-example.cfg \
    linux/arch/x86/boot/bzImage \
    busybox-1.36.1/initramfs.cpio.gz
```

## Configuration File Format

QEMU config files use INI-style format with sections:

```ini
[section-name]
  option = "value"
```

### Common Sections

#### Memory Configuration
```ini
[memory]
  size = "1G"
```

#### Machine Configuration
```ini
[machine]
  type = "pc"
  accel = "kvm"  # or "tcg"
```

#### CPU Configuration
```ini
[cpu]
  model = "host"  # or "qemu64", "Haswell", etc.
```

#### Network Configuration (TAP)
```ini
[netdev "mynet0"]
  type = "tap"
  id = "mynet0"
  ifname = "tap0"
  script = "no"
  downscript = "no"

[device "net"]
  driver = "virtio-net-pci"
  netdev = "mynet0"
```

#### Network Configuration (User-mode)
```ini
[netdev "mynet0"]
  type = "user"
  id = "mynet0"
  hostfwd = "udp::8080-:8080"
  hostfwd = "tcp::2222-:22"

[device "net"]
  driver = "virtio-net-pci"
  netdev = "mynet0"
```

#### Serial Console
```ini
[chardev "serial0"]
  backend = "stdio"

[device "serial0"]
  driver = "isa-serial"
  chardev = "serial0"
```

## What Can and Can't Be in Config Files

### ✅ Can be in Config Files:
- Memory (`-m`)
- CPU settings (`-cpu`)
- Machine type (`-machine`)
- Network devices (`-netdev`, `-device virtio-net-pci`)
- Disk devices (`-drive`, `-device virtio-blk-pci`)
- Serial/console devices (`-chardev`, `-device isa-serial`)
- Monitor settings (`-monitor`)
- Display settings (when using VNC/SPICE)

### ❌ Cannot be in Config Files (must be command-line):
- `-kernel` - Kernel image path
- `-initrd` - Initrd/initramfs path
- `-append` - Kernel command line arguments
- `-bios` - BIOS path
- `-drive file=...` - Some drive configurations work better via command-line

## Examples

### Example 1: Basic Config with TAP Networking

Create `qemu-tap.cfg`:
```ini
[memory]
  size = "1G"

[machine]
  type = "pc"
  accel = "kvm"

[cpu]
  model = "host"

[netdev "mynet0"]
  type = "tap"
  id = "mynet0"
  ifname = "tap0"
  script = "no"
  downscript = "no"

[device "net"]
  driver = "virtio-net-pci"
  netdev = "mynet0"

[chardev "serial0"]
  backend = "stdio"

[device "serial0"]
  driver = "isa-serial"
  chardev = "serial0"
```

Run:
```bash
qemu-system-x86_64 -readconfig qemu-tap.cfg \
    -kernel bzImage \
    -initrd initramfs.cpio.gz \
    -append "console=ttyS0" \
    -nographic
```

### Example 2: User-mode Networking Config

Create `qemu-user.cfg`:
```ini
[memory]
  size = "512M"

[machine]
  type = "pc"

[netdev "mynet0"]
  type = "user"
  id = "mynet0"
  hostfwd = "tcp::2222-:22"
  hostfwd = "udp::8080-:8080"

[device "net"]
  driver = "virtio-net-pci"
  netdev = "mynet0"
```

Run:
```bash
qemu-system-x86_64 -readconfig qemu-user.cfg \
    -kernel bzImage \
    -initrd initramfs.cpio.gz \
    -append "console=ttyS0" \
    -nographic
```

### Example 3: Using with run_qemu_linux.sh

```bash
# Use config file
./run_qemu_linux.sh --config qemu-config-example.cfg

# Or specify kernel/initrd explicitly
./run_qemu_linux.sh --config qemu-config-example.cfg \
    linux/arch/x86/boot/bzImage \
    busybox-1.36.1/initramfs.cpio.gz

# Mix config file with extra command-line args
./run_qemu_linux.sh --config qemu-config-example.cfg \
    -append "console=ttyS0 nokaslr" \
    -s -S  # Enable GDB debugging
```

## Advanced: Combining Config Files with Command Line

You can combine config files with command-line options. Command-line options take precedence:

```bash
# Config file sets memory to 1G, but command-line overrides to 2G
qemu-system-x86_64 -readconfig qemu-config.cfg -m 2G
```

## Generating Config from Existing Setup

If you have a working QEMU command but want to convert it to a config file:

1. Run your command with `-writeconfig`:
   ```bash
   qemu-system-x86_64 [your-options] -writeconfig my-config.cfg
   ```

2. Edit the generated config file:
   ```bash
   nano my-config.cfg
   ```

3. Use the config file:
   ```bash
   qemu-system-x86_64 -readconfig my-config.cfg \
       -kernel bzImage -initrd initramfs.cpio.gz
   ```

## Disabling Default Config Files

To prevent QEMU from loading system default config files:

```bash
qemu-system-x86_64 -nodefconfig -readconfig my-config.cfg
```

## Troubleshooting

### Config file not found
- Check the path is correct
- Use absolute paths: `/home/user/qemu-config.cfg`

### Options not working
- Some options (like `-kernel`, `-initrd`, `-append`) must be on command line
- Check QEMU version: `qemu-system-x86_64 -version`
- Verify syntax in config file (INI format)

### Conflicts between config and command-line
- Command-line options override config file settings
- Use `-nodefconfig` to avoid system defaults

## Resources

- QEMU Documentation: https://www.qemu.org/documentation/
- Config file format: See `qemu-system-x86_64 -writeconfig help`
- Example configs: `qemu-config-example.cfg`, `qemu-config-user.cfg`
