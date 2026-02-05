/* Linker script for MiniKraft (32-bit multiboot) */

ENTRY(_start)

SECTIONS
{
    . = 0x100000;  /* 1MB - standard kernel load address */
    
    /* PVH ELF note must come first for QEMU */
    .note.pvh : {
        *(.note.pvh)
    }
    
    /* Multiboot header must be within first 8KB for GRUB */
    /* Include it in .text section so it's in the first PT_LOAD segment */
    .text : {
        *(.multiboot)
        *(.text)
    }
    
    .rodata : {
        *(.rodata)
    }
    
    .data : {
        *(.data)
    }
    
    .bss : {
        *(.bss)
    }
}

