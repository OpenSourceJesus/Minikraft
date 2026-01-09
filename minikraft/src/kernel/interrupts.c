#include "interrupts.h"
#include "idt.h"
#include "pic.h"
#include "console.h"
#include <stddef.h>

/* Network interrupt handler (called from IRQ handler) */
static void (*network_interrupt_handler)(void) = NULL;

/* IRQ 11 handler (virtio-net typically uses IRQ 11) */
static void network_irq_handler(void) {
    /* Debug: Print that interrupt was received */
    extern void console_puts_serial(const char *s);
    console_puts_serial("[IRQ] Network interrupt received (IRQ 11)\n");
    
    if (network_interrupt_handler) {
        network_interrupt_handler();
    }
}

void register_network_interrupt_handler(void (*handler)(void)) {
    network_interrupt_handler = handler;
    
    /* Register IRQ 11 handler (interrupt 43 after PIC remapping) */
    register_interrupt_handler(43, network_irq_handler);
    
    /* Enable IRQ 11 in PIC */
    pic_enable_irq(11);
    
    console_puts_serial("[INTERRUPTS] Network interrupt handler registered (IRQ 11)\n");
}

