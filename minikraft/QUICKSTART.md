# MiniKraft Quick Start

## Prerequisites

```bash
# Install build tools and QEMU
sudo apt-get update
sudo apt-get install -y gcc qemu-system-x86 python3
```

## Build and Run

```bash
cd minikraft
python3 build.py
```

That's it! The build system will:
1. Compile all source files
2. Link the kernel
3. Create a bootable image
4. Automatically launch QEMU

## Manual Commands

```bash
# Just build
python3 build.py build

# Just run (rebuilds if needed)
python3 build.py run

# Clean build directory
python3 build.py clean

# See QEMU command without running
python3 build.py run --no-auto-run
```

## Exiting QEMU

Press `Ctrl+A` then `X` to exit.

## Customizing

Edit `src/app/app.c` to change the application code.

The kernel will automatically call `app_main()` after initialization.


