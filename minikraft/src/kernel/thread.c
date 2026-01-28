#include "thread.h"
#include "memory.h"
#include "interrupts.h"
#include "pic.h"
#include "console.h"
#include "string.h"
#include "io.h"

#define MAX_THREADS 32
#define DEFAULT_STACK_SIZE 4096
#define TIMER_IRQ 0
#define TIMER_INTERRUPT 32

/* Thread list */
static struct thread *thread_list = NULL;
static struct thread *current_thread = NULL;
static uint32_t next_tid = 1;
static int scheduler_active = 0;
static volatile int need_switch = 0;

/* Thread structures pool */
static struct thread threads[MAX_THREADS];
static int threads_used = 0;

/* Initialize a thread's stack for first execution */
static void setup_thread_stack(struct thread *t, thread_func_t func, void *arg) {
    /* Stack grows downward, so start at top */
    uint32_t *stack = (uint32_t *)((char *)t->stack_ptr - 16); /* Leave some space */
    
    /* Align stack to 16 bytes */
    stack = (uint32_t *)((uint32_t)stack & ~0xF);
    
    /* Push function argument */
    stack--;
    *stack = (uint32_t)arg;
    
    /* Push return address (thread_exit) */
    stack--;
    extern void thread_exit(void);
    *stack = (uint32_t)thread_exit;
    
    /* Push function address as if it was called */
    stack--;
    *stack = (uint32_t)func;
    
    /* Set ESP and EBP */
    t->esp = (uint32_t)stack;
    t->ebp = (uint32_t)stack;
    t->eip = (uint32_t)func;
    t->eflags = 0x202; /* Interrupts enabled */
    
    /* Initialize other registers */
    t->eax = 0;
    t->ebx = 0;
    t->ecx = 0;
    t->edx = 0;
    t->esi = 0;
    t->edi = 0;
}

/* Add thread to list */
static void thread_list_add(struct thread *t) {
    if (!thread_list) {
        thread_list = t;
        t->next = t;
        t->prev = t;
    } else {
        t->next = thread_list;
        t->prev = thread_list->prev;
        thread_list->prev->next = t;
        thread_list->prev = t;
    }
}

/* Remove thread from list */
static void thread_list_remove(struct thread *t) {
    if (t->next == t) {
        thread_list = NULL;
    } else {
        t->prev->next = t->next;
        t->next->prev = t->prev;
        if (thread_list == t) {
            thread_list = t->next;
        }
    }
    t->next = NULL;
    t->prev = NULL;
}

/* Get next ready thread */
static struct thread *thread_get_next_ready(void) {
    if (!thread_list) return NULL;
    
    struct thread *start = current_thread ? current_thread : thread_list;
    struct thread *t = start;
    
    do {
        t = t->next;
        if (t->state == THREAD_READY || t->state == THREAD_RUNNING) {
            return t;
        }
    } while (t != start);
    
    return start; /* Return at least something if list not empty */
}

void thread_init(void) {
    memset(threads, 0, sizeof(threads));
    threads_used = 0;
    thread_list = NULL;
    current_thread = NULL;
    next_tid = 1;
    scheduler_active = 0;
    need_switch = 0;
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[THREAD] Threading system initialized\n");
#endif
}

int thread_create(thread_func_t func, void *arg, size_t stack_size) {
    if (threads_used >= MAX_THREADS) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[THREAD] ERROR: Maximum threads reached\n");
#endif
        return -1;
    }
    
    if (stack_size == 0) {
        stack_size = DEFAULT_STACK_SIZE;
    }
    
    /* Allocate thread structure */
    struct thread *t = &threads[threads_used++];
    memset(t, 0, sizeof(struct thread));
    
    /* Allocate stack */
    t->stack_base = kmalloc(stack_size);
    if (!t->stack_base) {
#ifdef ENABLE_LOGGING
        console_puts_serial("[THREAD] ERROR: Failed to allocate stack\n");
#endif
        threads_used--;
        return -1;
    }
    
    /* Stack pointer starts at top (grows downward) */
    t->stack_ptr = (void *)((char *)t->stack_base + stack_size);
    t->stack_size = stack_size;
    
    /* Set thread ID */
    t->tid = next_tid++;
    t->state = THREAD_READY;
    
    /* Setup stack */
    setup_thread_stack(t, func, arg);
    
    /* Add to thread list */
    thread_list_add(t);
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[THREAD] Created thread ");
    char buf[16];
    uint32_t n = t->tid;
    int i = 0;
    if (n == 0) {
        buf[i++] = '0';
    } else {
        char tmp[16];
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
    
    return t->tid;
}

void thread_yield(void) {
    if (!scheduler_active) return;
    need_switch = 1;
    thread_switch();
}

struct thread *thread_current(void) {
    return current_thread;
}

struct thread *thread_get(uint32_t tid) {
    if (!thread_list) return NULL;
    
    struct thread *t = thread_list;
    do {
        if (t->tid == tid) {
            return t;
        }
        t = t->next;
    } while (t != thread_list);
    
    return NULL;
}

void thread_exit(void) {
    struct thread *t = current_thread;
    if (!t) return;
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[THREAD] Thread ");
    char buf[16];
    uint32_t n = t->tid;
    int i = 0;
    if (n == 0) {
        buf[i++] = '0';
    } else {
        char tmp[16];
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
    console_puts_serial(" exiting\n");
#endif
    
    t->state = THREAD_TERMINATED;
    
    /* Free stack */
    if (t->stack_base) {
        kfree(t->stack_base);
        t->stack_base = NULL;
    }
    
    /* Remove from list */
    thread_list_remove(t);
    
    /* Switch to next thread */
    current_thread = NULL;
    thread_switch();
    
    /* Should never reach here */
    for(;;) asm volatile("hlt");
}

/* Timer interrupt handler */
static void timer_interrupt_handler(void) {
    /* Set flag for context switch */
    if (scheduler_active) {
        need_switch = 1;
    }
}

/* Context switch - simplified version for demonstration */
/* Note: Full implementation requires assembly to save/restore all registers */
void thread_switch(void) {
    if (!scheduler_active || !need_switch) return;
    
    struct thread *next = thread_get_next_ready();
    if (!next) {
        need_switch = 0;
        return;
    }
    
    struct thread *prev = current_thread;
    
    /* If switching to same thread, do nothing */
    if (next == prev && prev && prev->state == THREAD_READY) {
        need_switch = 0;
        return;
    }
    
    /* Update thread states */
    if (prev) {
        prev->state = THREAD_READY;
    }
    
    current_thread = next;
    next->state = THREAD_RUNNING;
    need_switch = 0;
    
    /* Note: Actual context switching (saving/restoring registers) */
    /* would happen here via assembly code. For a minimal demo, */
    /* we use cooperative threading where threads call thread_yield() */
}

void scheduler_start(void) {
    if (scheduler_active) return;
    
    /* Register timer interrupt handler */
    register_interrupt_handler(TIMER_INTERRUPT, timer_interrupt_handler);
    
    /* Enable timer interrupt (IRQ 0) */
    pic_enable_irq(TIMER_IRQ);
    
    /* Initialize PIT (Programmable Interval Timer) for 100 Hz */
    /* Channel 0, Mode 3 (square wave), binary mode */
    /* 1193180 Hz / 100 Hz = 11931 (divisor) */
    uint16_t divisor = 11931;
    outb(0x43, 0x36); /* Channel 0, Mode 3, binary */
    outb(0x40, divisor & 0xFF); /* Low byte */
    outb(0x40, (divisor >> 8) & 0xFF); /* High byte */
    
    scheduler_active = 1;
    
#ifdef ENABLE_LOGGING
    console_puts_serial("[SCHEDULER] Scheduler started (100 Hz timer)\n");
    console_puts_serial("[SCHEDULER] Note: Using cooperative threading (threads must yield)\n");
#endif
}
