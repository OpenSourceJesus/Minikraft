# MiniKraft - Minimal Unikernel

A miniature version of Unikraft with a Python-based build system and automatic QEMU integration.

## Features

- **Minimal unikernel** - Boots directly without an OS
- **Python build system** - No Makefiles, pure Python
- **Auto-run in QEMU** - Automatically launches after build
- **Simple architecture** - Easy to understand and modify

## Structure

```
minikraft/
├── src/
│   ├── boot/          # Bootloader code
│   ├── kernel/         # Kernel code (console, memory, etc.)
│   └── app/            # Application code
├── build.py            # Python build system
└── README.md
```

## Requirements

- GCC toolchain (gcc, as, ld)
- QEMU (`qemu-system-x86_64`)
- Python 3

Install on Ubuntu/Debian:
```bash
sudo apt-get install gcc qemu-system-x86 python3
```

## Quick Start

```bash
cd minikraft
python3 build.py
```

This will:
1. Clean the build directory
2. Build the unikernel
3. Automatically run it in QEMU

## Commands

```bash
# Build only
python3 build.py build

# Clean build directory
python3 build.py clean

# Run in QEMU (builds if needed)
python3 build.py run

# Build and run (default)
python3 build.py all

# Print QEMU command without running
python3 build.py run --no-auto-run
```

## Exiting QEMU

Press `Ctrl+A` then `X` to exit QEMU.

## Customization

### Adding Your Application

Edit `src/app/app.c` to add your application logic. The `app_main()` function is called after kernel initialization.

### Adding Kernel Features

Add new source files in `src/kernel/` and they will be automatically compiled.

### Build Configuration

Edit `build.py` to modify:
- Compiler flags
- Linker script
- QEMU arguments
- Memory settings

## How It Works

1. **Bootloader** (`boot.S`) - Sets up protected mode and jumps to kernel
2. **Kernel** (`kernel.c`) - Initializes console, memory, and calls application
3. **Application** (`app.c`) - Your code runs here
4. **Build System** (`build.py`) - Compiles everything and creates bootable image
5. **QEMU** - Runs the unikernel in a virtual machine

## Differences from Unikraft

- **Simpler** - No complex library system
- **Python build** - Instead of Makefiles
- **Minimal** - Only essential features
- **Self-contained** - Everything in one directory

## Troubleshooting

**"No suitable GCC toolchain found"**
- Install gcc: `sudo apt-get install gcc`
- Or install cross-compiler: `sudo apt-get install gcc-x86-64-elf`

**QEMU not found**
- Install: `sudo apt-get install qemu-system-x86`

**Build fails**
- Check that all source files are present
- Verify GCC is working: `gcc --version`

**Kernel doesn't boot**
- Check QEMU output for errors
- Verify linker script is correct
- Try with `-no-auto-run` to see QEMU command

## Testing the Echo Server

The echo server receives Ethernet frames and echoes them back by swapping MAC addresses.

### With User-Mode Networking (Default)

User-mode networking doesn't create a visible interface, so direct testing from the host is limited. The echo server will:
- Print device information (MAC address, MTU)
- Wait for incoming packets
- Echo any received packets and print: `Echoed packet #N (X bytes)`

To verify it's working:
1. Watch the console output - you'll see echo messages when packets arrive
2. The server is running if you see "Echo Server Running" message

### Testing Methods

**Method 1: Watch Console Output**
- Simply observe the MiniKraft console
- If packets arrive, you'll see "Echoed packet #N" messages

**Method 2: Use arping (requires guest IP)**
```bash
# QEMU user-mode networking typically assigns 10.0.2.15 to guest
sudo arping -c 5 10.0.2.15
```

**Method 3: Use TAP Networking (for easier testing)**
```bash
# Create TAP interface
sudo ip tuntap add mode tap name tap0
sudo ip addr add 192.168.100.1/24 dev tap0
sudo ip link set tap0 up

# Then you can test from host using the tap0 interface
# (Note: TAP networking requires modifying build.py)
```

## License

This is a minimal educational implementation. Use as you wish.

