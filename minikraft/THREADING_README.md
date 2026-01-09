# MiniKraft Threading Support

This document describes the threading implementation in MiniKraft.

## Overview

Multithreading support has been added to MiniKraft with the following components:

1. **Threading Infrastructure** (`src/kernel/thread.h`, `src/kernel/thread.c`)
   - Thread Control Block (TCB) structure
   - Thread creation and management
   - Basic scheduler with timer interrupt support
   - Thread state management (RUNNING, READY, BLOCKED, TERMINATED)

2. **Integration**
   - Threading system initialized in `kernel_main()`
   - Timer interrupt (IRQ 0) configured for preemption
   - Programmable Interval Timer (PIT) set to 100 Hz

## Implementation Details

### Thread Control Block

Each thread has:
- Thread ID (tid)
- State (RUNNING, READY, BLOCKED, TERMINATED)
- Stack pointer and stack base
- Saved CPU context (registers)
- Links for circular thread list

### Thread Creation

Threads are created with `thread_create()`:
```c
int thread_create(thread_func_t func, void *arg, size_t stack_size);
```

### Thread Scheduling

The scheduler uses:
- Timer interrupt (IRQ 0) at 100 Hz for preemption signaling
- Round-robin scheduling through circular thread list
- Cooperative threading (threads must call `thread_yield()`)

### Limitations

**Note:** The current implementation is a foundation for threading. Full preemptive context switching requires assembly code to:
- Save all CPU registers (EAX, EBX, ECX, EDX, ESI, EDI, EBP, ESP, EIP, EFLAGS, segment registers)
- Restore registers when switching to a thread
- Properly handle interrupt frames

The current code provides the infrastructure, but context switching needs to be completed with assembly routines.

## Test Application

A test application is provided in `src/app/thread_test.c` that demonstrates:
- Creating two threads (A and B)
- Threads printing 'a' and 'b' alternately
- Thread coordination using flags and `thread_yield()`

## Python Script

A Python demonstration script (`thread_demo_signal.py`) shows the concept using Python's threading and signal modules:

```bash
python3 thread_demo_signal.py
```

This script:
- Creates two threads that print 'a' and 'b'
- Uses SIGALRM (timer interrupt) to trigger alternation
- Demonstrates interrupt-driven thread synchronization

## Future Work

To complete the threading implementation:

1. **Assembly Context Switch**
   - Implement `thread_switch_asm()` in assembly
   - Save current thread's registers
   - Load next thread's registers
   - Return from interrupt to new thread

2. **Preemptive Scheduling**
   - Modify timer interrupt handler to perform context switch
   - Save interrupt frame for current thread
   - Restore interrupt frame for next thread

3. **Thread Synchronization**
   - Mutexes
   - Semaphores
   - Condition variables

4. **Thread Joining**
   - `thread_join()` function
   - Wait for thread completion

## Usage

To use threading in your application:

```c
#include "../kernel/thread.h"

void my_thread_func(void *arg) {
    /* Thread code */
    while (1) {
        /* Do work */
        thread_yield();  /* Yield to other threads */
    }
    thread_exit();
}

void app_main(void) {
    thread_init();
    
    thread_create(my_thread_func, NULL, 4096);
    
    scheduler_start();  /* Enable timer interrupts */
    
    /* Main loop */
    while (1) {
        thread_yield();
    }
}
```

## Files

- `src/kernel/thread.h` - Threading API
- `src/kernel/thread.c` - Threading implementation
- `src/app/thread_test.c` - Test application
- `thread_demo_signal.py` - Python demonstration script
- `THREADING_README.md` - This file

