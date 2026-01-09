#ifndef IDT_H
#define IDT_H

#include <stdint.h>

/* IDT entry structure (interrupt gate descriptor) */
struct idt_entry {
    uint16_t base_low;      /* Lower 16 bits of ISR address */
    uint16_t selector;      /* Code segment selector */
    uint8_t  zero;          /* Always zero */
    uint8_t  flags;         /* Type and attributes */
    uint16_t base_high;     /* Upper 16 bits of ISR address */
} __attribute__((packed));

/* IDT pointer structure for lidt instruction */
struct idt_ptr {
    uint16_t limit;         /* Size of IDT - 1 */
    uint32_t base;          /* Base address of IDT */
} __attribute__((packed));

/* Interrupt frame structure (pushed by CPU on interrupt) */
struct interrupt_frame {
    uint32_t gs, fs, es, ds;
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax;
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags, useresp, ss;
};

/* Interrupt handler function type */
typedef void (*interrupt_handler_t)(void);

/* Initialize the IDT */
void idt_init(void);

/* Set an IDT entry */
void idt_set_gate(uint8_t num, uint32_t base, uint16_t sel, uint8_t flags);

/* Register an interrupt handler */
void register_interrupt_handler(uint8_t interrupt, interrupt_handler_t handler);

#endif /* IDT_H */

