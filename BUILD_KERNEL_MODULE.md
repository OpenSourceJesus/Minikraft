# Building the Kernel Module

## Prerequisites

1. **Kernel headers** - You need the kernel source/headers for your running kernel
2. **Build tools** - `make`, `gcc`, and other standard build tools
3. **Root access** - Required to load/unload the module

### Check if kernel headers are installed:

```bash
# Check if kernel headers exist
ls -d /lib/modules/$(uname -r)/build

# If not found, install kernel headers (Ubuntu/Debian):
sudo apt-get install linux-headers-$(uname -r)

# Or on Fedora/RHEL:
sudo dnf install kernel-devel-$(uname -r)
```

## Building the Module

### Method 1: Using the Makefile (Recommended)

```bash
# Build the module
make -f Makefile.kernel

# This will create: kernel_module_example.ko
```

### Method 2: Manual build command

```bash
# Build directly
make -C /lib/modules/$(uname -r)/build M=$(pwd) modules
```

## Loading the Module

```bash
# Load the module (requires root)
sudo insmod kernel_module_example.ko

# Check if it loaded successfully
lsmod | grep kernel_module_example

# View kernel messages
dmesg | tail -20
```

## Unloading the Module

```bash
# Unload the module
sudo rmmod kernel_module_example

# Verify it's unloaded
lsmod | grep kernel_module_example

# Check kernel messages
dmesg | tail -10
```

## Troubleshooting

### Error: "No rule to make target 'modules'"

**Problem**: Kernel headers not found or incorrect path.

**Solution**:
```bash
# Check kernel version
uname -r

# Verify headers exist
ls -la /lib/modules/$(uname -r)/build

# Install headers if missing (see Prerequisites above)
```

### Error: "Permission denied"

**Problem**: Need root privileges to load/unload modules.

**Solution**: Use `sudo` for `insmod` and `rmmod` commands.

### Error: "Invalid module format" or "version magic"

**Problem**: Module compiled for different kernel version.

**Solution**: 
```bash
# Clean and rebuild
make -f Makefile.kernel clean
make -f Makefile.kernel
```

### Error: "ioremap failed" in kernel messages

**Problem**: Physical address may be invalid or not accessible.

**Solution**: Modify `PHYS_ADDR` in `kernel_module_example.c` to a valid address for your system.

## Viewing Module Information

```bash
# View module info
modinfo kernel_module_example.ko

# View kernel log messages
dmesg | grep kernel_module

# Follow kernel messages in real-time
sudo dmesg -w
```

## Clean Build

```bash
# Remove all build artifacts
make -f Makefile.kernel clean
```



