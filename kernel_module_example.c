/*
 * Kernel Module Example: Direct Physical Memory Access
 * 
 * This demonstrates how kernel modules (.ko) access physical memory
 * compared to user-space programs.
 * 
 * Compile with: make -C /lib/modules/$(uname -r)/build M=$(pwd) modules
 * Load with: sudo insmod kernel_module_example.ko
 * Unload with: sudo rmmod kernel_module_example
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/io.h>          // For ioremap/iounmap
#include <linux/mm.h>           // For memory management
#include <linux/slab.h>         // For kmalloc/kfree
#include <linux/uaccess.h>      // For copy_to_user/copy_from_user

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Example");
MODULE_DESCRIPTION("Kernel module demonstrating direct memory access");

// Example: Physical address to access (adjust for your system)
#define PHYS_ADDR 0x1000
#define SIZE 4096

static void __iomem *io_mem = NULL;

/**
 * Kernel modules can use ioremap() to map physical memory
 * This works even when /dev/mem is restricted
 */
static int map_physical_memory_kernel(void) {
    // ioremap() maps physical addresses to kernel virtual addresses
    // No /dev/mem needed, no user-space restrictions
    io_mem = ioremap(PHYS_ADDR, SIZE);
    
    if (!io_mem) {
        printk(KERN_ERR "Failed to ioremap physical address 0x%x\n", PHYS_ADDR);
        return -1;
    }
    
    printk(KERN_INFO "Successfully mapped physical 0x%x to kernel virtual %p\n", 
           PHYS_ADDR, io_mem);
    return 0;
}

/**
 * Read from physical memory using kernel-space functions
 */
static void read_physical_memory_kernel(void) {
    if (!io_mem) {
        printk(KERN_ERR "Memory not mapped!\n");
        return;
    }
    
    // Use readb/readw/readl for different sizes
    // These handle memory barriers and are safe for MMIO
    u8 byte_val = readb(io_mem);
    u16 word_val = readw(io_mem);
    u32 dword_val = readl(io_mem);
    
    printk(KERN_INFO "Read from physical memory:\n");
    printk(KERN_INFO "  Byte:  0x%02x\n", byte_val);
    printk(KERN_INFO "  Word:  0x%04x\n", word_val);
    printk(KERN_INFO "  Dword: 0x%08x\n", dword_val);
}

/**
 * Write to physical memory using kernel-space functions
 */
static void write_physical_memory_kernel(void) {
    if (!io_mem) {
        printk(KERN_ERR "Memory not mapped!\n");
        return;
    }
    
    // Use writeb/writew/writel for different sizes
    writeb(0xAA, io_mem);
    writew(0xBBBB, io_mem);
    writel(0xCCCCCCCC, io_mem);
    
    printk(KERN_INFO "Wrote to physical memory\n");
}

/**
 * Kernel modules can access kernel virtual memory directly
 * No restrictions, full access to all kernel memory
 */
static void access_kernel_memory(void) {
    void *kernel_ptr;
    
    // Allocate kernel memory
    kernel_ptr = kmalloc(1024, GFP_KERNEL);
    if (!kernel_ptr) {
        printk(KERN_ERR "kmalloc failed\n");
        return;
    }
    
    // Direct access - no restrictions
    memset(kernel_ptr, 0x42, 1024);
    printk(KERN_INFO "Allocated and accessed kernel memory at %p\n", kernel_ptr);
    
    kfree(kernel_ptr);
}

/**
 * Kernel modules can access user-space memory (with proper functions)
 */
static int access_user_memory(unsigned long user_addr, void *kernel_buf, size_t len) {
    // Must use copy_from_user/copy_to_user for safety
    // Direct access would cause page faults
    if (copy_from_user(kernel_buf, (void __user *)user_addr, len)) {
        printk(KERN_ERR "copy_from_user failed\n");
        return -EFAULT;
    }
    
    return 0;
}

static int __init kernel_module_init(void) {
    printk(KERN_INFO "Kernel module loaded\n");
    printk(KERN_INFO "Demonstrating kernel-space memory access capabilities\n");
    
    // Example 1: Map physical memory
    if (map_physical_memory_kernel() == 0) {
        read_physical_memory_kernel();
        // write_physical_memory_kernel();  // Uncomment to test write
    }
    
    // Example 2: Access kernel memory
    access_kernel_memory();
    
    return 0;
}

static void __exit kernel_module_exit(void) {
    if (io_mem) {
        iounmap(io_mem);
        printk(KERN_INFO "Unmapped physical memory\n");
    }
    
    printk(KERN_INFO "Kernel module unloaded\n");
}

module_init(kernel_module_init);
module_exit(kernel_module_exit);

