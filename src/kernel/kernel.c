/* Minimal kernel for x86_64 */

#include "kernel.h"
#include "console.h"
#include "memory.h"
#include "idt.h"
#include "pic.h"

/* Kernel entry point */
void kernel_main(void) {
    /* Initialize console */
    console_init();
    
    /* Output to serial first (for QEMU -nographic) */
#ifdef ENABLE_LOGGING
    console_puts_serial("Kernel started!\n");
    console_puts_serial("========================================\n");
    console_puts_serial("MiniKraft - Minimal Unikernel\n");
    console_puts_serial("========================================\n\n");
    
    /* Also output to VGA (if available) */
    console_puts("========================================\n");
    console_puts("MiniKraft - Minimal Unikernel\n");
    console_puts("========================================\n\n");
    
    /* Initialize memory management */
    console_puts_serial("[KERNEL] Initializing memory management...\n");
#endif
    memory_init();
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] Memory management initialized\n");
    
    /* Initialize interrupt infrastructure */
    console_puts_serial("[KERNEL] Initializing interrupt infrastructure...\n");
#endif
    idt_init();
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] IDT initialized\n");
#endif
    pic_init();
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] PIC initialized\n");
    
    /* Enable interrupts */
    console_puts_serial("[KERNEL] Enabling interrupts...\n");
#endif
    asm volatile("sti");
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] Interrupts enabled\n");
#endif
    
#ifdef BARE_METAL
    /* Skip virtio/networking on bare metal - it only works in virtualized environments */
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] BARE_METAL mode: Skipping virtio/networking initialization\n");
    console_puts("[KERNEL] BARE_METAL mode: Networking disabled\n");
#endif
#else
    /* Register virtio drivers explicitly (constructors don't work in freestanding) */
    /* Note: virtio only works in virtualized environments (QEMU, etc.) */
    /* On real hardware, this will fail gracefully and continue without networking */
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] Registering virtio drivers...\n");
#endif
    extern void virtio_net_register_driver(void);
    virtio_net_register_driver();
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] Virtio drivers registered\n");
    
    /* Register socket families explicitly */
    console_puts_serial("[KERNEL] Registering socket families...\n");
#endif
    extern void netlink_socket_register_family(void);
    netlink_socket_register_family();
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] Socket families registered\n");
    
    /* Initialize virtio bus (discover devices and register drivers) */
    /* This will scan PCI bus - on real hardware it won't find virtio devices */
    /* and will fall back to stub mode gracefully */
    console_puts_serial("[KERNEL] Initializing virtio bus (will fail gracefully on real hardware)...\n");
#endif
    extern void virtio_bus_init(void);
    virtio_bus_init();
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] Virtio initialization complete\n");
#endif
#endif
    
    /* Initialize threading system */
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] Initializing threading system...\n");
#endif
    extern void thread_init(void);
    thread_init();
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] Threading system initialized\n");
    
    /* Call application main */
    console_puts_serial("[KERNEL] Calling application main...\n");
    console_puts("[KERNEL] Starting application...\n");
#endif
    extern void app_main(void);
    app_main();
#ifdef ENABLE_LOGGING
    console_puts_serial("[KERNEL] Application returned\n");
#endif
    
    /* Halt if app returns */
    for(;;) {
        asm volatile("hlt");
    }
}

