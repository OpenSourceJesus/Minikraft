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
#ifdef ENABLE_LOGGING
    extern void console_puts_serial(const char *s);
    console_puts_serial("[IRQ] Network interrupt received (IRQ 11)\n");
#endif
    
    /* Send EOI to PIC to acknowledge interrupt */
    extern void pic_send_eoi(uint8_t irq);
    pic_send_eoi(11);
    
    if (network_interrupt_handler) {
        network_interrupt_handler();
    }
}

void register_network_interrupt_handler(void (*handler)(void)) {
    #ifdef ENABLE_LOGGING
    console_puts_serial("[INTERRUPTS] Inside register_network_interrupt_handler, step 1\n");
#endif
    network_interrupt_handler = handler;
    #ifdef ENABLE_LOGGING
    console_puts_serial("[INTERRUPTS] Inside register_network_interrupt_handler, step 2\n");
#endif
    
    /* Register IRQ 11 handler (interrupt 43 after PIC remapping) */
    #ifdef ENABLE_LOGGING
    console_puts_serial("[INTERRUPTS] About to call register_interrupt_handler(43)\n");
#endif
    register_interrupt_handler(43, network_irq_handler);
    #ifdef ENABLE_LOGGING
    console_puts_serial("[INTERRUPTS] After register_interrupt_handler(43)\n");
#endif
    
    /* Enable IRQ 11 in PIC */
    #ifdef ENABLE_LOGGING
    console_puts_serial("[INTERRUPTS] About to call pic_enable_irq(11)\n");
#endif
    pic_enable_irq(11);
    #ifdef ENABLE_LOGGING
    console_puts_serial("[INTERRUPTS] After pic_enable_irq(11)\n");
#endif
    
    #ifdef ENABLE_LOGGING
    console_puts_serial("[INTERRUPTS] Network interrupt handler registered (IRQ 11)\n");
#endif
    #ifdef ENABLE_LOGGING
    console_puts_serial("[INTERRUPTS] Returning from register_network_interrupt_handler\n");
#endif
}

