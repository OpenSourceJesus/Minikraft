# Hardware Interrupt Implementation

## Overview

Hardware interrupt support has been fully implemented for MiniKraft, enabling the echo server to work reliably using interrupt-driven packet processing instead of inefficient polling.

## Components Implemented

### 1. Interrupt Descriptor Table (IDT)
- **Files**: `src/kernel/idt.h`, `src/kernel/idt.c`, `src/kernel/idt_asm.S`
- **Purpose**: Sets up the IDT to handle CPU exceptions (0-31) and hardware interrupts (32-47)
- **Features**:
  - 256 interrupt entries
  - Exception handlers for all CPU exceptions
  - IRQ handlers for hardware interrupts (32-47 after PIC remapping)
  - Assembly stubs that save/restore CPU state

### 2. Programmable Interrupt Controller (PIC)
- **Files**: `src/kernel/pic.h`, `src/kernel/pic.c`
- **Purpose**: Initializes and manages the 8259A PIC chips
- **Features**:
  - Remaps IRQs 0-15 to interrupts 32-47 (avoiding CPU exception range)
  - Enables/disables specific IRQs
  - Sends End-of-Interrupt (EOI) commands

### 3. Interrupt Infrastructure
- **Files**: `src/kernel/interrupts.h`, `src/kernel/interrupts.c`
- **Purpose**: High-level interrupt management
- **Features**:
  - Network interrupt handler registration
  - IRQ 11 handler for virtio-net device
  - Helper functions to enable/disable interrupts

### 4. I/O Port Functions
- **File**: `src/kernel/io.h`
- **Purpose**: Common I/O port access functions (inb/outb/inw/outw)
- **Usage**: Used by PIC and other hardware drivers

### 5. Network Event Handler
- **File**: `src/lib/netdev_core.c`
- **Changes**: Implemented `uk_netdev_drv_rx_event()` to signal packet arrival
- **Purpose**: Called by virtio-net driver when packets arrive via interrupt

### 6. Echo Server Updates
- **File**: `src/app/app.c`
- **Changes**:
  - Registered network interrupt handler
  - Changed from polling loop to interrupt-driven processing
  - Uses `hlt` instruction when waiting (saves CPU)
  - Processes all available packets when interrupt occurs

## How It Works

1. **Initialization** (in `kernel_main()`):
   - IDT is initialized with all exception and IRQ handlers
   - PIC is initialized and remapped
   - Interrupts are enabled with `sti` instruction

2. **Network Interrupt Flow**:
   - Packet arrives at virtio-net device
   - Device raises IRQ 11 (interrupt 43 after remapping)
   - CPU saves state and jumps to `irq11` handler
   - Assembly stub saves all registers and calls `irq_handler()`
   - `irq_handler()` calls registered network interrupt handler
   - Network handler sets `netdev_packet_received` flag
   - EOI is sent to PIC
   - CPU returns from interrupt

3. **Echo Server Processing**:
   - Main loop checks `netdev_packet_received` flag
   - When flag is set, processes all available packets
   - Uses `hlt` instruction when no packets (saves CPU)
   - Interrupt wakes CPU from halt state

## Benefits

1. **Reliability**: No packet loss from missed polling windows
2. **Efficiency**: CPU only processes packets when they arrive
3. **Power Saving**: Uses `hlt` instruction when idle
4. **Scalability**: Can handle high packet rates without busy-waiting

## Testing

To test the interrupt-driven echo server:

```bash
cd minikraft
python3 build.py build
python3 build.py run
```

In another terminal:
```bash
cd minikraft
python3 test_udp_echo.py
```

The echo server should now reliably receive and echo UDP packets using hardware interrupts.

## Technical Details

### IRQ Mapping
- IRQ 0-7: Master PIC (interrupts 32-39)
- IRQ 8-15: Slave PIC (interrupts 40-47)
- IRQ 11: Virtio-net device (interrupt 43)

### Interrupt Frame Structure
```c
struct interrupt_frame {
    uint32_t gs, fs, es, ds;
    uint32_t edi, esi, ebp, esp, ebx, edx, ecx, eax;
    uint32_t int_no, err_code;
    uint32_t eip, cs, eflags, useresp, ss;
};
```

### IDT Entry Format
- Base address: 32-bit ISR address
- Selector: Code segment (0x08 for kernel)
- Flags: 0x8E (interrupt gate, present, DPL=0)

## Files Created/Modified

### New Files
- `src/kernel/io.h` - I/O port functions
- `src/kernel/idt.h` - IDT definitions
- `src/kernel/idt.c` - IDT implementation
- `src/kernel/idt_asm.S` - Assembly interrupt stubs
- `src/kernel/pic.h` - PIC definitions
- `src/kernel/pic.c` - PIC implementation
- `src/kernel/interrupts.h` - Interrupt management
- `src/kernel/interrupts.c` - Interrupt handlers

### Modified Files
- `src/kernel/kernel.c` - Added interrupt initialization
- `src/lib/netdev_core.c` - Implemented event handler
- `src/app/app.c` - Changed to interrupt-driven processing

## Notes

- Interrupts are enabled after kernel initialization completes
- The system uses legacy PIC (8259A), not APIC/IOAPIC
- All interrupt handlers run with interrupts disabled (cli in stubs)
- Interrupts are re-enabled after handler completes (iret instruction)

