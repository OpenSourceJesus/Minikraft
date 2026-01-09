/* Minimal entry point for x86_64 unikernel */
/* Multiboot-compatible header */

.section .multiboot
.align 4
multiboot_header:
    .long 0x1BADB002              /* Magic */
    .long 0x00000000              /* Flags */
    .long -(0x1BADB002 + 0x00000000)  /* Checksum */

.section .text
.global _start
.code32

_start:
    /* Set up stack */
    mov $stack_top, %esp
    
    /* Clear direction flag */
    cld
    
    /* Note: Can't use BIOS interrupts in protected mode */
    /* VGA mode will be set by kernel via register writes */
    
    /* Simple serial output test - try to output '!' to COM1 */
    /* Assume serial might already be initialized by BIOS */
    /* Add timeout to prevent infinite hang if serial port doesn't exist */
    mov $1000, %ecx  /* Timeout counter */
    mov $0x3F8, %dx
    add $5, %dx  /* Line status register (0x3FD) */
    
    /* Wait for transmitter ready with timeout */
serial_wait:
    inb %dx, %al
    test $0x20, %al  /* Bit 5 = Transmit Holding Register Empty */
    jnz serial_ready
    dec %ecx
    jnz serial_wait
    jmp skip_serial  /* Skip serial output if timeout */
    
serial_ready:
    /* Output character */
    mov $0x3F8, %dx  /* Data register */
    mov $'!', %al
    outb %al, %dx
    
    /* Output newline with timeout */
    mov $1000, %ecx
    mov $0x3F8, %dx
    add $5, %dx
serial_wait2:
    inb %dx, %al
    test $0x20, %al
    jnz serial_ready2
    dec %ecx
    jnz serial_wait2
    jmp skip_serial
    
serial_ready2:
    mov $0x3F8, %dx
    mov $'\n', %al
    outb %al, %dx
    
skip_serial:
    
    /* Call kernel main */
    /* Note: If we get here, boot.S executed successfully */
    call kernel_main
    
    /* Halt if kernel returns */
halt_loop:
    cli
    hlt
    jmp halt_loop

.section .bss
.align 16
stack_bottom:
    .skip 16384  /* 16KB stack */
stack_top:

