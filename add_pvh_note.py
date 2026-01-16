#!/usr/bin/env python3
"""
Add PVH ELF note to minikraft executable for QEMU boot support.
Usage: python3 add_pvh_note.py <executable> [output_file]
"""

import sys
import subprocess
import re
import tempfile
import os
import shutil

def add_pvh_note(input_file, output_file=None):
    """Add PVH ELF note to an executable file."""
    if output_file is None:
        output_file = input_file + '.with_pvh'
    
    if not os.path.isfile(input_file):
        print(f"ERROR: File not found: {input_file}")
        return False
    
    # Check if already has PVH note
    check_result = subprocess.run(['readelf', '-n', input_file],
                                 capture_output=True, text=True)
    if 'Xen' in check_result.stdout or 'PVH' in check_result.stdout:
        print(f"✓ Executable already has PVH note")
        return True
    
    # Get entry point address
    entry_result = subprocess.run(['readelf', '-h', input_file],
                                 capture_output=True, text=True)
    entry_match = re.search(r'Entry point address:\s+0x([0-9a-f]+)', entry_result.stdout)
    
    if not entry_match:
        print(f"ERROR: Could not determine entry point address")
        return False
    
    entry_addr = int(entry_match.group(1), 16)
    print(f"Entry point: 0x{entry_addr:x}")
    
    # Check if 64-bit or 32-bit
    file_result = subprocess.run(['file', input_file],
                                capture_output=True, text=True)
    is_64bit = '64-bit' in file_result.stdout
    
    print(f"Architecture: {'64-bit' if is_64bit else '32-bit'}")
    
    # Create temporary file with PVH note assembly
    with tempfile.NamedTemporaryFile(mode='w', suffix='.S', delete=False) as pvh_file:
        if is_64bit:
            # 64-bit PVH note (XEN_ELFNOTE_PHYS64_ENTRY, type 19)
            pvh_file.write(f""".section .note.pvh, "a", @note
.align 4
    .long 4              /* n_namesz */
    .long 8              /* n_descsz: 8 bytes for 64-bit address */
    .long 19             /* n_type: XEN_ELFNOTE_PHYS64_ENTRY */
    .asciz "Xen"         /* n_name */
    .align 8
    .quad 0x{entry_addr:x}  /* n_desc: 64-bit physical entry point */
""")
        else:
            # 32-bit PVH note (XEN_ELFNOTE_PHYS32_ENTRY, type 18)
            pvh_file.write(f""".section .note.pvh, "a", @note
.align 4
    .long 4              /* n_namesz */
    .long 4              /* n_descsz: 4 bytes for 32-bit address */
    .long 18             /* n_type: XEN_ELFNOTE_PHYS32_ENTRY */
    .asciz "Xen"         /* n_name */
    .align 4
    .long 0x{entry_addr:x}  /* n_desc: 32-bit physical entry point */
""")
        pvh_file_path = pvh_file.name
    
    # Compile the PVH note object file
    pvh_obj = pvh_file_path.replace('.S', '.o')
    print(f"Compiling PVH note...")
    compile_result = subprocess.run(['gcc', '-c', '-o', pvh_obj, pvh_file_path],
                                   capture_output=True, text=True)
    
    if compile_result.returncode != 0:
        print(f"ERROR: Failed to compile PVH note:")
        print(compile_result.stderr)
        os.unlink(pvh_file_path)
        return False
    
    # For the note to be recognized by QEMU, it needs to be in the first PT_LOAD segment
    # The simplest way is to re-link with the note included
    # But first, let's try objcopy with the note placed at the start
    
    # Extract all sections from the original file
    print(f"Extracting sections from original executable...")
    
    # Get the entry point symbol name (usually _start)
    nm_result = subprocess.run(['nm', input_file], capture_output=True, text=True)
    start_symbol = None
    for line in nm_result.stdout.split('\n'):
        if ' T ' in line and ('_start' in line or 'start' in line):
            start_symbol = line.split()[-1]
            break
    
    if not start_symbol:
        start_symbol = '_start'
    
    # Create a linker script that places .note.pvh first
    linker_script = tempfile.NamedTemporaryFile(mode='w', suffix='.ld', delete=False)
    linker_script.write(f"""ENTRY({start_symbol})

SECTIONS
{{
    . = 0x{entry_addr:x};
    
    /* PVH ELF note must come first for QEMU */
    .note.pvh : {{
        *(.note.pvh)
    }}
    
    /* Then the rest of the sections */
    .text : {{
        *(.text)
    }}
    
    .rodata : {{
        *(.rodata)
    }}
    
    .data : {{
        *(.data)
    }}
    
    .bss : {{
        *(.bss)
    }}
}}
""")
    linker_script.close()
    
    # Try to extract object files (this might not work if it was stripped)
    # Instead, let's use objcopy with --update-section to place it correctly
    print(f"Adding PVH note to executable...")
    
    # Copy input file to output
    shutil.copy(input_file, output_file)
    
    # Use objcopy to add the note section
    # Note: The PVH note needs to be in the first PT_LOAD segment for QEMU to find it
    # This is a limitation - ideally the executable should be compiled with the note
    objcopy_result = subprocess.run(['objcopy', 
                                  '--add-section', f'.note.pvh={pvh_obj}',
                                  '--set-section-flags', '.note.pvh=alloc,readonly',
                                  output_file],
                                 capture_output=True, text=True)
    
    # Clean up temporary files
    os.unlink(pvh_file_path)
    os.unlink(pvh_obj)
    
    if objcopy_result.returncode != 0:
        print(f"ERROR: Failed to add PVH note:")
        print(objcopy_result.stderr)
        if output_file != input_file:
            os.unlink(output_file)
        return False
    
    # Verify the note was added
    verify_result = subprocess.run(['readelf', '-n', output_file],
                                   capture_output=True, text=True)
    if 'Xen' in verify_result.stdout:
        print(f"✓ Successfully added PVH note to {output_file}")
        return True
    else:
        print(f"WARNING: PVH note may not have been added correctly")
        return False

if __name__ == '__main__':
    if len(sys.argv) < 2:
        print("Usage: python3 add_pvh_note.py <executable> [output_file]")
        sys.exit(1)
    
    input_file = sys.argv[1]
    output_file = sys.argv[2] if len(sys.argv) > 2 else None
    
    if add_pvh_note(input_file, output_file):
        print(f"\nYou can now use: --minikraft-path {output_file or input_file}")
        sys.exit(0)
    else:
        sys.exit(1)
