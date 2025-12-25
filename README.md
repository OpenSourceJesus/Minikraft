# Bypassing Virtual Memory on Linux

This repository demonstrates how to access physical memory directly on Linux, bypassing the virtual memory system.

## Overview

Virtual memory is an abstraction layer that maps virtual addresses to physical addresses. To bypass it and access physical memory directly, you typically need to:

1. **Use `/dev/mem`** - A character device that provides access to physical memory
2. **Use `mmap()`** - Map physical memory pages into your process's virtual address space
3. **Require root privileges** - Direct physical memory access requires superuser permissions

## Methods

### Method 1: Using /dev/mem (Traditional Approach)

The program `physical_memory_access.c` demonstrates this approach:

```c
fd = open("/dev/mem", O_RDWR | O_SYNC);
virt_addr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, phys_addr);
```

**Limitations:**
- Modern kernels restrict `/dev/mem` access for security (CONFIG_STRICT_DEVMEM)
- Only accessible memory ranges are allowed
- Requires root privileges

### Method 2: Using Kernel Modules

For more reliable access, especially to hardware registers, use a kernel module with `ioremap()`:

```c
// In kernel module
void __iomem *io_mem = ioremap(phys_addr, size);
```

### Method 3: Using /dev/kmem (Deprecated)

`/dev/kmem` provides access to kernel virtual memory, but it's:
- Deprecated in most modern kernels
- Disabled by default
- Still requires root

## Building and Running

```bash
# Compile
make

# Run (requires root)
sudo ./physical_memory_access
```

## Security Considerations

⚠️ **WARNING**: Direct physical memory access is extremely dangerous:
- Can crash the system
- Can corrupt data
- Can cause hardware damage
- Requires root privileges
- Modern kernels restrict this for security

## Kernel Configuration

If `/dev/mem` access is restricted, you may need to:

1. **Disable STRICT_DEVMEM** (not recommended for production):
   ```bash
   # In kernel config: CONFIG_STRICT_DEVMEM=n
   ```

2. **Use kernel modules** for hardware access (recommended)

3. **Use specialized drivers** for specific hardware

## Alternative Approaches

For most use cases, you don't need to bypass virtual memory:

- **Memory-mapped files**: Use `mmap()` with regular files
- **Shared memory**: Use POSIX shared memory (`shm_open()`)
- **Hardware access**: Use proper device drivers or `/sys` and `/proc` interfaces

## Legal and Ethical Note

Only use these techniques on:
- Systems you own
- Systems you have explicit permission to test
- For legitimate purposes (driver development, system debugging, etc.)

## References

- `mmap(2)` man page
- `/dev/mem` device documentation
- Linux kernel memory management documentation



