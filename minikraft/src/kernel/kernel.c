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
    memory_init();
    console_puts_serial("[KERNEL] Memory management initialized\n");
    
    /* Initialize interrupt infrastructure */
    console_puts_serial("[KERNEL] Initializing interrupt infrastructure...\n");
    idt_init();
    console_puts_serial("[KERNEL] IDT initialized\n");
    pic_init();
    console_puts_serial("[KERNEL] PIC initialized\n");
    
    /* Enable interrupts */
    console_puts_serial("[KERNEL] Enabling interrupts...\n");
    asm volatile("sti");
    console_puts_serial("[KERNEL] Interrupts enabled\n");
    
#ifdef BARE_METAL
    /* Skip virtio/networking on bare metal - it only works in virtualized environments */
    console_puts_serial("[KERNEL] BARE_METAL mode: Skipping virtio/networking initialization\n");
    console_puts("[KERNEL] BARE_METAL mode: Networking disabled\n");
#else
    /* Register virtio drivers explicitly (constructors don't work in freestanding) */
    /* Note: virtio only works in virtualized environments (QEMU, etc.) */
    /* On real hardware, this will fail gracefully and continue without networking */
    console_puts_serial("[KERNEL] Registering virtio drivers...\n");
    extern void virtio_net_register_driver(void);
    virtio_net_register_driver();
    console_puts_serial("[KERNEL] Virtio drivers registered\n");
    
    /* Register socket families explicitly */
    console_puts_serial("[KERNEL] Registering socket families...\n");
    extern void netlink_socket_register_family(void);
    netlink_socket_register_family();
    console_puts_serial("[KERNEL] Socket families registered\n");
    
    /* Initialize virtio bus (discover devices and register drivers) */
    /* This will scan PCI bus - on real hardware it won't find virtio devices */
    /* and will fall back to stub mode gracefully */
    console_puts_serial("[KERNEL] Initializing virtio bus (will fail gracefully on real hardware)...\n");
    extern void virtio_bus_init(void);
    virtio_bus_init();
    console_puts_serial("[KERNEL] Virtio initialization complete\n");
#endif
    
    /* Initialize threading system */
    console_puts_serial("[KERNEL] Initializing threading system...\n");
    extern void thread_init(void);
    thread_init();
    console_puts_serial("[KERNEL] Threading system initialized\n");
    
    /* Call application main */
    console_puts_serial("[KERNEL] Calling application main...\n");
    console_puts("[KERNEL] Starting application...\n");
    extern void app_main(const char *arg);
#ifdef ECHO_MODE
    app_main("echo");
#else
    app_main(NULL);
#endif
    console_puts_serial("[KERNEL] Application returned\n");
    
    /* Halt if app returns */
    for(;;) {
        asm volatile("hlt");
    }
}

