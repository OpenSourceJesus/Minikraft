/* Interrupt Service Routine stubs for x86 */

/* Macro to create ISR stub without error code */
.macro ISR_NOERRCODE num
.global isr\num
isr\num:
    cli
    push $0          /* Push dummy error code */
    push $\num        /* Push interrupt number */
    jmp isr_common_stub
.endm

/* Macro to create ISR stub with error code */
.macro ISR_ERRCODE num
.global isr\num
isr\num:
    cli
    push $\num        /* Push interrupt number (error code already on stack) */
    jmp isr_common_stub
.endm

/* Exception handlers (0-31) */
ISR_NOERRCODE 0
ISR_NOERRCODE 1
ISR_NOERRCODE 2
ISR_NOERRCODE 3
ISR_NOERRCODE 4
ISR_NOERRCODE 5
ISR_NOERRCODE 6
ISR_NOERRCODE 7
ISR_ERRCODE 8
ISR_NOERRCODE 9
ISR_ERRCODE 10
ISR_ERRCODE 11
ISR_ERRCODE 12
ISR_ERRCODE 13
ISR_ERRCODE 14
ISR_NOERRCODE 15
ISR_NOERRCODE 16
ISR_NOERRCODE 17
ISR_NOERRCODE 18
ISR_NOERRCODE 19
ISR_NOERRCODE 20
ISR_NOERRCODE 21
ISR_NOERRCODE 22
ISR_NOERRCODE 23
ISR_NOERRCODE 24
ISR_NOERRCODE 25
ISR_NOERRCODE 26
ISR_NOERRCODE 27
ISR_NOERRCODE 28
ISR_NOERRCODE 29
ISR_NOERRCODE 30
ISR_NOERRCODE 31

/* IRQ handlers (32-47) - all use same stub */
.macro IRQ num, int_num
.global irq\num
irq\num:
    cli
    push $0          /* Dummy error code */
    push $\int_num   /* Interrupt number */
    jmp irq_common_stub
.endm

IRQ 0, 32
IRQ 1, 33
IRQ 2, 34
IRQ 3, 35
IRQ 4, 36
IRQ 5, 37
IRQ 6, 38
IRQ 7, 39
IRQ 8, 40
IRQ 9, 41
IRQ 10, 42
IRQ 11, 43
IRQ 12, 44
IRQ 13, 45
IRQ 14, 46
IRQ 15, 47

/* Common ISR stub - saves all registers and calls C handler */
.extern isr_handler
isr_common_stub:
    /* Save all registers */
    pusha           /* Pushes edi, esi, ebp, esp, ebx, edx, ecx, eax */
    push %ds
    push %es
    push %fs
    push %gs
    
    /* Load kernel data segment */
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    
    /* Call C handler */
    push %esp       /* Push pointer to interrupt_frame */
    call isr_handler
    add $4, %esp    /* Remove argument */
    
    /* Restore registers */
    pop %gs
    pop %fs
    pop %es
    pop %ds
    popa
    
    /* Remove error code and interrupt number */
    add $8, %esp
    
    /* Return from interrupt */
    iret

/* Common IRQ stub - same as ISR but calls irq_handler */
.extern irq_handler
irq_common_stub:
    /* Save all registers */
    pusha
    push %ds
    push %es
    push %fs
    push %gs
    
    /* Load kernel data segment */
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %es
    mov %ax, %fs
    mov %ax, %gs
    
    /* Call C IRQ handler */
    push %esp       /* Push pointer to interrupt_frame */
    call irq_handler
    add $4, %esp
    
    /* Restore registers */
    pop %gs
    pop %fs
    pop %es
    pop %ds
    popa
    
    /* Remove error code and interrupt number */
    add $8, %esp
    
    /* Return from interrupt */
    iret

