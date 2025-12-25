# Quick Build Guide for Kernel Module

## ✅ Successfully Built!

The module `kernel_module_example.ko` has been built and is ready to use.

## How to Build

The kernel build system requires the Makefile to be named exactly **"Makefile"** (not "Makefile.kernel").

### Method 1: Copy and Build (Easiest)

```bash
# Copy Makefile.kernel to Makefile
cp Makefile.kernel Makefile

# Build
make
```

### Method 2: Direct Command (No Makefile needed)

```bash
# Create a simple Makefile with just the module name
echo "obj-m += kernel_module_example.o" > Makefile

# Build with correct compiler
make -C /lib/modules/$(uname -r)/build M=$(pwd) CC=x86_64-linux-gnu-gcc-12 modules
```

## Load the Module

```bash
# Load (requires root)
sudo insmod kernel_module_example.ko

# Check it loaded
lsmod | grep kernel_module_example
dmesg | tail -20

# Unload
sudo rmmod kernel_module_example
```

## Key Points

1. **Makefile name**: Must be "Makefile" (kernel build system requirement)
2. **Compiler**: Use `x86_64-linux-gnu-gcc-12` (or `gcc-12`) to match kernel
3. **Root required**: Loading/unloading modules needs sudo

## Module Info

```bash
modinfo kernel_module_example.ko
```

Shows:
- License: GPL
- Description: Kernel module demonstrating direct memory access
- Author: Example



