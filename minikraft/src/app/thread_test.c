/* Simple threading test - prints 'a' and 'b' on separate threads */

#include "../kernel/thread.h"
#include "../kernel/console.h"
#include <stdint.h>

static volatile int running = 1;
static volatile int print_a = 1;
static volatile int print_b = 0;

/* Thread A - prints 'a' */
static void thread_a_func(void *arg) {
    (void)arg; /* Unused */
    
    console_puts_serial("[THREAD A] Started\n");
    
    while (running) {
        if (print_a) {
            console_puts_serial("a");
            print_a = 0;
            print_b = 1;
            thread_yield(); /* Yield to other thread */
        }
        /* Small delay */
        volatile int delay = 1000;
        while (delay-- > 0);
    }
    
    console_puts_serial("[THREAD A] Exiting\n");
    thread_exit();
}

/* Thread B - prints 'b' */
static void thread_b_func(void *arg) {
    (void)arg; /* Unused */
    
    console_puts_serial("[THREAD B] Started\n");
    
    while (running) {
        if (print_b) {
            console_puts_serial("b");
            print_b = 0;
            print_a = 1;
            thread_yield(); /* Yield to other thread */
        }
        /* Small delay */
        volatile int delay = 1000;
        while (delay-- > 0);
    }
    
    console_puts_serial("[THREAD B] Exiting\n");
    thread_exit();
}

/* Main thread test function */
void thread_test_main(void) {
    console_puts_serial("\n");
    console_puts_serial("========================================\n");
    console_puts_serial("MiniKraft Threading Test\n");
    console_puts_serial("========================================\n\n");
    
    /* Initialize threading system */
    thread_init();
    
    /* Create thread A */
    int tid_a = thread_create(thread_a_func, NULL, 4096);
    if (tid_a < 0) {
        console_puts_serial("[ERROR] Failed to create thread A\n");
        return;
    }
    
    /* Create thread B */
    int tid_b = thread_create(thread_b_func, NULL, 4096);
    if (tid_b < 0) {
        console_puts_serial("[ERROR] Failed to create thread B\n");
        return;
    }
    
    console_puts_serial("Created threads A (tid=");
    char buf[16];
    uint32_t n = tid_a;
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
    console_puts_serial(") and B (tid=");
    n = tid_b;
    i = 0;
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
    console_puts_serial(")\n");
    
    console_puts_serial("\nThreads will print 'a' and 'b' alternating...\n");
    console_puts_serial("Output: ");
    
    /* Start scheduler (enables timer interrupts) */
    scheduler_start();
    
    /* Run for a while, then stop */
    volatile uint32_t counter = 0;
    while (counter < 10000000) {
        counter++;
        if (counter % 1000000 == 0) {
            console_puts_serial("\n[MAIN] Still running...\n");
        }
    }
    
    /* Stop threads */
    running = 0;
    console_puts_serial("\n[MAIN] Stopping threads...\n");
    
    /* Wait a bit */
    counter = 0;
    while (counter < 1000000) {
        counter++;
    }
    
    console_puts_serial("[MAIN] Thread test complete\n");
}

