#include "pic.h"
#include "io.h"
#include "console.h"

/* Remap PIC interrupts to 32-47 (avoiding conflicts with CPU exceptions 0-31) */
#define PIC1_OFFSET     0x20
#define PIC2_OFFSET     0x28

void pic_init(void) {
    /* Save masks */
    uint8_t a1 = inb(PIC1_DATA);
    uint8_t a2 = inb(PIC2_DATA);
    
    /* Start initialization sequence */
    outb(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    outb(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    
    /* Set interrupt vector offsets */
    outb(PIC1_DATA, PIC1_OFFSET);
    io_wait();
    outb(PIC2_DATA, PIC2_OFFSET);
    io_wait();
    
    /* Tell master PIC about slave at IRQ2 */
    outb(PIC1_DATA, 4);
    io_wait();
    /* Tell slave PIC its cascade identity */
    outb(PIC2_DATA, 2);
    io_wait();
    
    /* Set 8086 mode */
    outb(PIC1_DATA, ICW4_8086);
    io_wait();
    outb(PIC2_DATA, ICW4_8086);
    io_wait();
    
    /* Restore masks */
    outb(PIC1_DATA, a1);
    outb(PIC2_DATA, a2);
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[PIC] Programmable Interrupt Controller initialized\n");
    console_puts_serial("[PIC] IRQs remapped to interrupts 32-47\n");
#endif
}

void pic_enable_irq(uint8_t irq) {
    uint16_t port;
    uint8_t value;
    
    if (irq < 8) {
        port = PIC1_DATA;
    } else {
        port = PIC2_DATA;
        irq -= 8;
    }
    
    value = inb(port) & ~(1 << irq);
    outb(port, value);
}

void pic_disable_irq(uint8_t irq) {
    uint16_t port;
    uint8_t value;
    
    if (irq < 8) {
        port = PIC1_DATA;
    } else {
        port = PIC2_DATA;
        irq -= 8;
    }
    
    value = inb(port) | (1 << irq);
    outb(port, value);
}

void pic_send_eoi(uint8_t irq) {
    if (irq >= 8) {
        outb(PIC2_COMMAND, PIC_EOI);
    }
    outb(PIC1_COMMAND, PIC_EOI);
}

