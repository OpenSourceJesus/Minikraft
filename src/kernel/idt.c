#include "idt.h"
#include "io.h"
#include "string.h"
#include "console.h"

#define IDT_ENTRIES 256

/* IDT table */
static struct idt_entry idt[IDT_ENTRIES];
static struct idt_ptr idtp;

/* Array of interrupt handler function pointers */
static interrupt_handler_t interrupt_handlers[IDT_ENTRIES];

/* Assembly ISR stubs - defined in idt_asm.S */
extern void isr0();
extern void isr1();
extern void isr2();
extern void isr3();
extern void isr4();
extern void isr5();
extern void isr6();
extern void isr7();
extern void isr8();
extern void isr9();
extern void isr10();
extern void isr11();
extern void isr12();
extern void isr13();
extern void isr14();
extern void isr15();
extern void isr16();
extern void isr17();
extern void isr18();
extern void isr19();
extern void isr20();
extern void isr21();
extern void isr22();
extern void isr23();
extern void isr24();
extern void isr25();
extern void isr26();
extern void isr27();
extern void isr28();
extern void isr29();
extern void isr30();
extern void isr31();

/* IRQ handlers (32-47) */
extern void irq0();
extern void irq1();
extern void irq2();
extern void irq3();
extern void irq4();
extern void irq5();
extern void irq6();
extern void irq7();
extern void irq8();
extern void irq9();
extern void irq10();
extern void irq11();
extern void irq12();
extern void irq13();
extern void irq14();
extern void irq15();

/* Common interrupt handler stub */
extern void isr_common_stub();

void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags) {
    idt[num].base_low = base & 0xFFFF;
    idt[num].base_high = (base >> 16) & 0xFFFF;
    idt[num].selector = sel;
    idt[num].zero = 0;
    idt[num].flags = flags;
}

void register_interrupt_handler(uint8_t interrupt, interrupt_handler_t handler) {
    interrupt_handlers[interrupt] = handler;
}

/* Common interrupt handler called from assembly */
void isr_handler(struct interrupt_frame *frame) {
    /* Call registered handler if exists */
    if (interrupt_handlers[frame->int_no]) {
        interrupt_handlers[frame->int_no]();
    } else {
        /* Unhandled exception - print error */
#ifdef ENABLE_LOGGING
        console_puts_serial("[ISR] Unhandled exception: ");
        char buf[32];
        memset(buf, 0, sizeof(buf));
        uint32_t n = frame->int_no;
        int i = 0;
        if (n == 0) {
            buf[i++] = '0';
        } else {
            char tmp[32];
            int j = 0;
            while (n > 0) {
                tmp[j++] = '0' + (n % 10);
                n /= 10;
            }
            for (int k = j - 1; k >= 0; k--) {
                buf[i++] = tmp[k];
            }
        }
        buf[i] = '\0';
        console_puts_serial(buf);
        console_puts_serial("\n");
#endif
    }
}

/* IRQ handler called from assembly */
void irq_handler(struct interrupt_frame *frame) {
    /* Handle IRQ */
    /* After PIC remapping, IRQ 0-15 map to interrupts 32-47 */
    uint8_t irq = frame->int_no - 32;
    
    /* Call registered handler if exists */
    if (interrupt_handlers[frame->int_no]) {
        interrupt_handlers[frame->int_no]();
    }
    
    /* Send EOI to PIC */
    if (irq >= 8) {
        outb(0xA0, 0x20);  /* Send EOI to slave PIC */
    }
    outb(0x20, 0x20);  /* Send EOI to master PIC */
}

void idt_init(void) {
    /* Initialize IDT pointer */
    idtp.limit = sizeof(struct idt_entry) * IDT_ENTRIES - 1;
    idtp.base = (uint32_t)&idt;
    
    /* Clear IDT */
    memset(&idt, 0, sizeof(idt));
    memset(interrupt_handlers, 0, sizeof(interrupt_handlers));
    
    /* Set up exception handlers (0-31) */
    idt_set_gate(0, (uint32_t)isr0, 0x08, 0x8E);  /* Divide by zero */
    idt_set_gate(1, (uint32_t)isr1, 0x08, 0x8E);  /* Debug */
    idt_set_gate(2, (uint32_t)isr2, 0x08, 0x8E);  /* NMI */
    idt_set_gate(3, (uint32_t)isr3, 0x08, 0x8E);  /* Breakpoint */
    idt_set_gate(4, (uint32_t)isr4, 0x08, 0x8E);  /* Overflow */
    idt_set_gate(5, (uint32_t)isr5, 0x08, 0x8E);  /* Bound range */
    idt_set_gate(6, (uint32_t)isr6, 0x08, 0x8E);  /* Invalid opcode */
    idt_set_gate(7, (uint32_t)isr7, 0x08, 0x8E);  /* Device not available */
    idt_set_gate(8, (uint32_t)isr8, 0x08, 0x8E);  /* Double fault */
    idt_set_gate(9, (uint32_t)isr9, 0x08, 0x8E);  /* Coprocessor segment */
    idt_set_gate(10, (uint32_t)isr10, 0x08, 0x8E); /* Invalid TSS */
    idt_set_gate(11, (uint32_t)isr11, 0x08, 0x8E); /* Segment not present */
    idt_set_gate(12, (uint32_t)isr12, 0x08, 0x8E); /* Stack fault */
    idt_set_gate(13, (uint32_t)isr13, 0x08, 0x8E); /* General protection */
    idt_set_gate(14, (uint32_t)isr14, 0x08, 0x8E); /* Page fault */
    idt_set_gate(15, (uint32_t)isr15, 0x08, 0x8E); /* Reserved */
    idt_set_gate(16, (uint32_t)isr16, 0x08, 0x8E); /* x87 FPU error */
    idt_set_gate(17, (uint32_t)isr17, 0x08, 0x8E); /* Alignment check */
    idt_set_gate(18, (uint32_t)isr18, 0x08, 0x8E); /* Machine check */
    idt_set_gate(19, (uint32_t)isr19, 0x08, 0x8E); /* SIMD floating point */
    idt_set_gate(20, (uint32_t)isr20, 0x08, 0x8E); /* Virtualization */
    idt_set_gate(21, (uint32_t)isr21, 0x08, 0x8E); /* Reserved */
    idt_set_gate(22, (uint32_t)isr22, 0x08, 0x8E); /* Reserved */
    idt_set_gate(23, (uint32_t)isr23, 0x08, 0x8E); /* Reserved */
    idt_set_gate(24, (uint32_t)isr24, 0x08, 0x8E); /* Reserved */
    idt_set_gate(25, (uint32_t)isr25, 0x08, 0x8E); /* Reserved */
    idt_set_gate(26, (uint32_t)isr26, 0x08, 0x8E); /* Reserved */
    idt_set_gate(27, (uint32_t)isr27, 0x08, 0x8E); /* Reserved */
    idt_set_gate(28, (uint32_t)isr28, 0x08, 0x8E); /* Reserved */
    idt_set_gate(29, (uint32_t)isr29, 0x08, 0x8E); /* Reserved */
    idt_set_gate(30, (uint32_t)isr30, 0x08, 0x8E); /* Reserved */
    idt_set_gate(31, (uint32_t)isr31, 0x08, 0x8E); /* Reserved */
    
    /* Set up IRQ handlers (32-47) */
    idt_set_gate(32, (uint32_t)irq0, 0x08, 0x8E);  /* Timer */
    idt_set_gate(33, (uint32_t)irq1, 0x08, 0x8E);  /* Keyboard */
    idt_set_gate(34, (uint32_t)irq2, 0x08, 0x8E);  /* Cascade */
    idt_set_gate(35, (uint32_t)irq3, 0x08, 0x8E);  /* COM2 */
    idt_set_gate(36, (uint32_t)irq4, 0x08, 0x8E);  /* COM1 */
    idt_set_gate(37, (uint32_t)irq5, 0x08, 0x8E);  /* LPT2 */
    idt_set_gate(38, (uint32_t)irq6, 0x08, 0x8E);  /* Floppy */
    idt_set_gate(39, (uint32_t)irq7, 0x08, 0x8E);  /* LPT1 */
    idt_set_gate(40, (uint32_t)irq8, 0x08, 0x8E);  /* RTC */
    idt_set_gate(41, (uint32_t)irq9, 0x08, 0x8E);  /* Free */
    idt_set_gate(42, (uint32_t)irq10, 0x08, 0x8E); /* Free */
    idt_set_gate(43, (uint32_t)irq11, 0x08, 0x8E); /* Free (often used by virtio-net) */
    idt_set_gate(44, (uint32_t)irq12, 0x08, 0x8E); /* Mouse */
    idt_set_gate(45, (uint32_t)irq13, 0x08, 0x8E); /* FPU */
    idt_set_gate(46, (uint32_t)irq14, 0x08, 0x8E); /* Primary ATA */
    idt_set_gate(47, (uint32_t)irq15, 0x08, 0x8E); /* Secondary ATA */
    
    /* Load IDT */
    asm volatile("lidt %0" : : "m"(idtp));
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[IDT] Interrupt Descriptor Table initialized\n");
#endif
}

