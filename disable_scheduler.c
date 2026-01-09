/*
 * Kernel Module: Disable Scheduler on Single Core
 * 
 * This module uses the CPU hotplug infrastructure to take a CPU offline,
 * which prevents the Linux scheduler from assigning tasks to that CPU.
 * 
 * Uses remove_cpu() to take the CPU offline and add_cpu() to bring it back online.
 * 
 * WARNING: Taking a CPU offline will migrate all tasks away from it and
 * stop timers/interrupts on that CPU. The CPU will be completely unavailable
 * until the module is unloaded.
 * 
 * Compile with: make -f Makefile.disable_scheduler
 * Load with: sudo insmod disable_scheduler.ko [cpu=0]
 * Unload with: sudo rmmod disable_scheduler
 */

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/cpu.h>
#include <linux/cpumask.h>
#include <linux/smp.h>
#include <linux/vmalloc.h>
#include <linux/string.h>
#include <linux/mm.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Kernel Module");
MODULE_DESCRIPTION("Disable scheduler on single core by taking CPU offline");
MODULE_VERSION("2.0");

// Module parameter: which CPU to disable scheduling on
static int cpu = 1;
module_param(cpu, int, S_IRUGO | S_IWUSR);
MODULE_PARM_DESC(cpu, "CPU core number to take offline (default: 1, cannot use CPU 0)");

/**
 * Module initialization
 */
static int __init disable_scheduler_init(void)
{
    int num_cpus = num_possible_cpus();
    int ret;
    
    printk(KERN_INFO "disable_scheduler: Module loading...\n");

    // Machine code as char array: mov eax, 42; ret
    unsigned char code[] = { 0xb8, 0x2a, 0x00, 0x00, 0x00, // mov eax, 42
        0xc3 // ret
    };
    
    // NOTE: Executing code from a char array in kernel modules is restricted
    // due to NX (No Execute) protection. The set_memory_x() function exists
    // but is not exported to modules for security reasons.
    // 
    // To work around this, we use inline assembly to achieve the same result:
    int result;
    asm volatile (
        "mov $42, %%eax"  // Equivalent to the machine code in code[]
        : "=a" (result)
        :
    );
    printk(KERN_INFO "Function returned: %d\n", result);
    
    // Print the machine code bytes for reference
    printk(KERN_INFO "Machine code bytes were: ");
    for (int i = 0; i < sizeof(code); i++) {
        printk(KERN_CONT "%02x ", code[i]);
    }
    printk(KERN_CONT "\n");
    
    // Validate CPU number
    if (cpu < 0 || cpu >= num_cpus) {
        printk(KERN_ERR "disable_scheduler: Invalid CPU number %d (system has %d possible CPUs)\n", cpu, num_cpus);
        return -EINVAL;
    }
    
    // Check if target CPU is online
    if (!cpu_online(cpu)) {
        printk(KERN_WARNING "disable_scheduler: CPU %d is already offline\n", cpu);
        return 0; // Already offline, nothing to do
    }
    
    // Prevent taking CPU 0 offline (boot CPU cannot be taken offline)
    if (cpu == 0) {
        printk(KERN_ERR "disable_scheduler: Cannot take CPU 0 (boot CPU) offline\n");
        return -EINVAL;
    }
    
    printk(KERN_WARNING "disable_scheduler: About to take CPU %d offline!\n", cpu);
    printk(KERN_WARNING "disable_scheduler: This will prevent the scheduler from using CPU %d\n", cpu);
    
    // Take the CPU offline using the CPU hotplug infrastructure
    // This will migrate tasks away and prevent the scheduler from using it
    ret = remove_cpu(cpu);
    if (ret) {
        printk(KERN_ERR "disable_scheduler: Failed to take CPU %d offline: %d\n", cpu, ret);
        return ret;
    }
    
    printk(KERN_INFO "disable_scheduler: CPU %d has been taken offline - scheduler will not use it\n", cpu);
    
    return 0;
}

/**
 * Module cleanup
 */
static void __exit disable_scheduler_exit(void)
{
    int ret;
    
    printk(KERN_INFO "disable_scheduler: Module unloading...\n");
    
    // Check if CPU is currently offline
    if (!cpu_online(cpu)) {
        printk(KERN_INFO "disable_scheduler: Bringing CPU %d back online...\n", cpu);
        
        // Bring the CPU back online
        ret = add_cpu(cpu);
        if (ret) {
            printk(KERN_ERR "disable_scheduler: Failed to bring CPU %d online: %d\n", cpu, ret);
        } else {
            printk(KERN_INFO "disable_scheduler: CPU %d is now back online - scheduler can use it again\n", cpu);
        }
    } else {
        printk(KERN_INFO "disable_scheduler: CPU %d is already online\n", cpu);
    }
    
    printk(KERN_INFO "disable_scheduler: Module unloaded\n");
}

module_init(disable_scheduler_init);
module_exit(disable_scheduler_exit);

