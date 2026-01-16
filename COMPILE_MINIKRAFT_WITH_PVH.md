# Compiling Minikraft with PVH Support for Custom Compiler

If you're compiling minikraft with a custom compiler, you need to include the PVH (Para-Virtualized Hardware) ELF note for QEMU to boot it with the `-kernel` option.

## The Problem

QEMU's `-kernel` option requires executables to have a PVH ELF note in the first PT_LOAD segment. This note tells QEMU:
- The entry point address
- That this is a PVH-compatible kernel

## Solution: Include PVH Note in Compilation

### 1. Include the PVH Source File

Make sure to compile `minikraft/src/boot/pvh.S` along with your other source files:

```bash
gcc -c minikraft/src/boot/pvh.S -o pvh.o
```

### 2. Use the Correct Linker Script

Use `minikraft/src/kernel/linker.ld` which ensures `.note.pvh` is placed first:

```bash
ld -T minikraft/src/kernel/linker.ld -o minikraft kernel.o pvh.o [other objects...]
```

### 3. PVH Note Format

The PVH note is defined in `minikraft/src/boot/pvh.S`:

**For 32-bit:**
- Type: `XEN_ELFNOTE_PHYS32_ENTRY` (18)
- Description: 32-bit entry point address

**For 64-bit:**
- Type: `XEN_ELFNOTE_PHYS64_ENTRY` (19)  
- Description: 64-bit entry point address

### 4. Verify the Note

After compilation, verify the PVH note is present:

```bash
readelf -n your_minikraft_executable | grep -i xen
```

You should see output like:
```
Displaying notes found in: .note.pvh
  Owner                Data size 	Description
  Xen                  0x00000004	Unknown note type: (0x00000012)
```

### 5. Check Entry Point

The entry point should be at 0x100000 (1MB):

```bash
readelf -h your_minikraft_executable | grep "Entry point"
```

Should show: `Entry point address: 0x100000`

## Example Build Command

```bash
# Compile all source files
gcc -c minikraft/src/boot/pvh.S -o pvh.o
gcc -c minikraft/src/boot/boot.S -o boot.o
gcc -c [other .c files] -o [object files]

# Link with the linker script
ld -m elf_i386 \
   -T minikraft/src/kernel/linker.ld \
   -o minikraft \
   pvh.o boot.o [other objects...]
```

## Why Post-Compilation Addition Doesn't Work

Using `objcopy` to add the PVH note after compilation doesn't work reliably because:
1. The note must be in the **first PT_LOAD segment**
2. QEMU looks for it at a specific offset in that segment
3. `objcopy` just adds a section, but doesn't ensure proper placement

The note must be included during linking with a proper linker script.

## Alternative: Use Standard Build

If you don't want to modify your build process, you can use the standard minikraft build:

```bash
cd minikraft
python3 build.py build
```

This will create `minikraft/build/minikraft.img` with proper PVH support.
