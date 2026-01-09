# MiniKraft Architecture

## Overview

MiniKraft is a minimal unikernel implementation inspired by Unikraft, but with a simplified Python-based build system and automatic QEMU integration.

## Components

### 1. Bootloader (`src/boot/boot.S`)
- Multiboot-compatible entry point
- Sets up 32-bit protected mode
- Initializes stack
- Jumps to kernel main

### 2. Kernel (`src/kernel/`)
- **kernel.c**: Main kernel entry point, initializes subsystems
- **console.c/h**: VGA text mode and serial console output
- **memory.c/h**: Simple memory allocator (kmalloc/kfree)

### 3. Application (`src/app/app.c`)
- User application code
- `app_main()` is called by kernel after initialization

### 4. Build System (`build.py`)
- Python-based build system (replaces Makefiles)
- Automatically finds and compiles all source files
- Creates multiboot-compatible kernel image
- Auto-runs in QEMU

## Build Process

1. **Discovery**: Finds all `.c` and `.S` files in `src/`
2. **Compilation**: Compiles each file to object files
3. **Linking**: Links objects using linker script
4. **Image Creation**: Creates bootable kernel image
5. **QEMU Launch**: Automatically runs in QEMU (optional)

## Memory Layout

- Kernel loaded at 0x100000 (1MB)
- Stack: 16KB at 0x90000
- VGA buffer: 0xB8000
- Serial port: COM1 (0x3F8)

## Differences from Real Unikraft

- **Simpler**: No library system, just kernel + app
- **Python Build**: Pure Python, no Makefiles
- **Minimal**: Only essential features
- **32-bit**: Uses 32-bit mode for simplicity
- **No Drivers**: Basic console only

## Extending

To add features:

1. **New Kernel Module**: Add `.c` file in `src/kernel/`
2. **New Library**: Add `.c` file in `src/lib/` (create directory)
3. **Application Code**: Edit `src/app/app.c`

The build system automatically discovers and compiles new files.


