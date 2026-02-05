/* PVH (Para-Virtualized Hardware) ELF Note for QEMU
 * This allows QEMU to boot the kernel directly with -kernel option
 * Format: XEN_ELFNOTE_PHYS32_ENTRY (type 18)
 */

.section .note.pvh, "a", @note
.align 4
    .long 4              /* n_namesz: Size of name field (4 for "Xen\0") */
    .long 4              /* n_descsz: Size of description field (4 bytes for 32-bit address) */
    .long 18             /* n_type: XEN_ELFNOTE_PHYS32_ENTRY */
    .asciz "Xen"         /* n_name: "Xen" null-terminated */
    .align 4
    .long _start         /* n_desc: 32-bit physical entry point address */

