#ifndef INTERRUPTS_H
#define INTERRUPTS_H

#include <stdint.h>

/* Network interrupt handler registration */
void register_network_interrupt_handler(void (*handler)(void));

/* Enable/disable interrupts */
static inline void enable_interrupts(void) {
    asm volatile("sti");
}

static inline void disable_interrupts(void) {
    asm volatile("cli");
}

#endif /* INTERRUPTS_H */

