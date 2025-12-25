/*
 * Physical Memory Access Example on Linux
 * 
 * This program demonstrates how to access physical memory directly,
 * bypassing the virtual memory system.
 * 
 * WARNING: This requires root privileges and can crash your system!
 * Modern kernels may restrict /dev/mem access for security.
 */

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <stdint.h>
#include <string.h>
#include <errno.h>

#define PAGE_SIZE 4096
#define PAGE_MASK (~(PAGE_SIZE - 1))

/**
 * Map physical memory to virtual address space
 * @param phys_addr: Physical address to map
 * @param size: Size of memory region to map
 * @return: Virtual address pointer, or MAP_FAILED on error
 */
void* map_physical_memory(off_t phys_addr, size_t size) {
    int fd;
    void* virt_addr;
    
    // Open /dev/mem - requires root privileges
    fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) {
        perror("open(/dev/mem) failed");
        fprintf(stderr, "Error: This requires root privileges!\n");
        return MAP_FAILED;
    }
    
    // Calculate aligned address and offset
    off_t page_offset = phys_addr & ~PAGE_MASK;
    off_t aligned_addr = phys_addr & PAGE_MASK;
    size_t map_size = size + page_offset;
    
    // Map physical memory into virtual address space
    virt_addr = mmap(NULL, map_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, aligned_addr);
    
    close(fd);
    
    if (virt_addr == MAP_FAILED) {
        perror("mmap failed");
        return MAP_FAILED;
    }
    
    // Return pointer adjusted for page offset
    return (void*)((char*)virt_addr + page_offset);
}

/**
 * Unmap physical memory
 */
int unmap_physical_memory(void* virt_addr, size_t size) {
    off_t page_offset = (off_t)virt_addr & ~PAGE_MASK;
    void* aligned_addr = (void*)((char*)virt_addr - page_offset);
    size_t map_size = size + page_offset;
    
    return munmap(aligned_addr, map_size);
}

/**
 * Example: Read from a specific physical address
 */
void read_physical_memory(off_t phys_addr, size_t size) {
    void* virt_addr = map_physical_memory(phys_addr, size);
    
    if (virt_addr == MAP_FAILED) {
        return;
    }
    
    printf("Physical address 0x%lx mapped to virtual address %p\n", 
           (unsigned long)phys_addr, virt_addr);
    
    // Read and display memory contents
    printf("Memory contents (first %zu bytes):\n", size);
    for (size_t i = 0; i < size && i < 64; i++) {
        if (i % 16 == 0) {
            printf("\n0x%04lx: ", (unsigned long)i);
        }
        printf("%02x ", ((unsigned char*)virt_addr)[i]);
    }
    printf("\n");
    
    unmap_physical_memory(virt_addr, size);
}

/**
 * Example: Write to a specific physical address
 * WARNING: Writing to wrong addresses can crash the system!
 */
void write_physical_memory(off_t phys_addr, void* data, size_t size) {
    void* virt_addr = map_physical_memory(phys_addr, size);
    
    if (virt_addr == MAP_FAILED) {
        return;
    }
    
    printf("Writing %zu bytes to physical address 0x%lx\n", size, (unsigned long)phys_addr);
    
    // Write data to physical memory
    memcpy(virt_addr, data, size);
    
    unmap_physical_memory(virt_addr, size);
}

int main(int argc, char* argv[]) {
    printf("Physical Memory Access Example\n");
    printf("==============================\n\n");
    
    // Check if running as root
    if (geteuid() != 0) {
        fprintf(stderr, "Error: This program must be run as root!\n");
        fprintf(stderr, "Virtual memory bypass requires root privileges.\n");
        return 1;
    }
    
    // Example 1: Read from a low physical address (e.g., BIOS data area)
    // WARNING: Be very careful with physical addresses!
    // Reading from 0x00000000 might work on some systems, but can be dangerous
    printf("Example 1: Attempting to read from physical address 0x1000\n");
    printf("(This is typically safe - it's in the BIOS data area)\n");
    read_physical_memory(0x1000, 64);
    
    printf("\n");
    
    // Example 2: Access memory-mapped I/O (if you know the address)
    // This is commonly used for hardware registers
    printf("Example 2: Memory-mapped I/O access\n");
    printf("(Uncomment and modify for your specific hardware)\n");
    // read_physical_memory(0xFED00000, 64);  // Example: ACPI tables
    
    printf("\n");
    printf("Note: Modern Linux kernels may restrict /dev/mem access.\n");
    printf("If mmap fails, you may need to:\n");
    printf("  1. Enable CONFIG_STRICT_DEVMEM=n in kernel config\n");
    printf("  2. Use /dev/kmem (also restricted) or kernel modules\n");
    printf("  3. Use ioremap() in a kernel module for hardware access\n");
    
    return 0;
}



