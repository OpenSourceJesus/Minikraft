# Building the Kernel Module - Step by Step

## Quick Start

**IMPORTANT**: The kernel build system requires the Makefile to be named exactly "Makefile". 

### Option 1: Copy Makefile.kernel to Makefile (Recommended)

```bash
# 1. Copy the Makefile
cp Makefile.kernel Makefile

# 2. Build the module
make
```

### Option 2: Use direct build command

```bash
# Build directly (no Makefile needed in current directory)
make -C /lib/modules/$(uname -r)/build M=$(pwd) CC=x86_64-linux-gnu-gcc-12 modules
```

# 2. Load the module (requires root)
sudo insmod kernel_module_example.ko

# 3. Check if it loaded
lsmod | grep kernel_module_example
dmesg | tail -20

# 4. Unload the module
sudo rmmod kernel_module_example
```

## Troubleshooting Compiler Issues

If you get an error like:
```
gcc: error: unrecognized command-line option '-ftrivial-auto-var-init=zero'
```

This means your GCC version doesn't support a flag the kernel build system is trying to use.

### Solution 1: Use the kernel's compiler (Recommended)

The kernel was built with `x86_64-linux-gnu-gcc-12`. Use that:

```bash
# Set CC environment variable
export CC=x86_64-linux-gnu-gcc-12
make -f Makefile.kernel
```

### Solution 2: Install matching compiler

```bash
# Ubuntu/Debian
sudo apt-get install gcc-12

# Then use it
export CC=gcc-12
make -f Makefile.kernel
```

### Solution 3: Modify kernel build flags (Advanced)

Create a file `Kbuild` in the module directory:

```makefile
ccflags-y += -Wno-error
```

Or modify the Makefile.kernel:

```makefile
all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules KCFLAGS="-Wno-error"
```

## Alternative: Direct Build Command

If the Makefile doesn't work, use the direct command:

```bash
make -C /lib/modules/$(uname -r)/build M=$(pwd) modules
```

## Verify Build Success

After building, you should see:
- `kernel_module_example.ko` - The loadable kernel module
- `kernel_module_example.o` - The object file
- `kernel_module_example.mod.c` - Generated module code
- `Module.symvers` - Symbol versions

```bash
ls -lh kernel_module_example.*
```

## Loading and Testing

```bash
# Load module
sudo insmod kernel_module_example.ko

# View kernel messages
dmesg | tail -20

# Check module info
modinfo kernel_module_example.ko

# Unload module
sudo rmmod kernel_module_example
```

## Common Issues

### "No rule to make target 'modules'"
- Install kernel headers: `sudo apt-get install linux-headers-$(uname -r)`

### "Permission denied"
- Use `sudo` for `insmod` and `rmmod`

### "Invalid module format"
- Clean and rebuild: `make -f Makefile.kernel clean && make -f Makefile.kernel`

### Module loads but ioremap fails
- The physical address may be invalid for your system
- Modify `PHYS_ADDR` in the source code to a valid address

