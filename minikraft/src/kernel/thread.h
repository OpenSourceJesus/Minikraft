#ifndef THREAD_H
#define THREAD_H

#include <stdint.h>
#include <stddef.h>

/* Thread states */
#define THREAD_RUNNING    0
#define THREAD_READY      1
#define THREAD_BLOCKED    2
#define THREAD_TERMINATED 3

/* Thread Control Block */
struct thread {
    uint32_t tid;                    /* Thread ID */
    uint32_t state;                  /* Thread state */
    void *stack_ptr;                 /* Stack pointer (top of stack) */
    void *stack_base;                /* Base of stack (for freeing) */
    size_t stack_size;               /* Stack size */
    
    /* Saved CPU context (registers) */
    uint32_t eax, ebx, ecx, edx;
    uint32_t esi, edi, ebp, esp;
    uint32_t eip;
    uint32_t eflags;
    
    struct thread *next;             /* Next thread in list */
    struct thread *prev;             /* Previous thread in list */
};

/* Thread function type */
typedef void (*thread_func_t)(void *arg);

/* Initialize threading system */
void thread_init(void);

/* Create a new thread */
int thread_create(thread_func_t func, void *arg, size_t stack_size);

/* Yield to next thread (voluntary context switch) */
void thread_yield(void);

/* Get current thread */
struct thread *thread_current(void);

/* Get thread by ID */
struct thread *thread_get(uint32_t tid);

/* Exit current thread */
void thread_exit(void);

/* Start scheduler (enables timer interrupts for preemption) */
void scheduler_start(void);

/* Context switch function (called from interrupt handler) */
void thread_switch(void);

#endif /* THREAD_H */

