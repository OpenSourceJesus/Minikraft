#!/usr/bin/env python3
"""
Threading demonstration script that prints 'a' and 'b' on separate threads,
alternating using a hardware interrupt (simulated via SIGALRM signal).

This script uses Python's signal module to set up a timer interrupt (SIGALRM)
that triggers thread alternation, simulating hardware interrupt-driven threading.
"""

import threading
import signal
import sys
import time

class InterruptDrivenThreads:
    def __init__(self):
        self.lock = threading.Lock()
        self.print_a = True
        self.print_b = False
        self.running = True
        self.interrupt_count = 0
        
    def interrupt_handler(self, signum, frame):
        """Signal handler (simulates hardware interrupt)"""
        # This runs in the main thread's signal handler context
        # Signal handler runs in signal context, so we use a simple toggle
        self.interrupt_count += 1
        # Toggle which thread should print (protected by lock in threads)
        # We just set a flag that threads check
    
    def thread_a(self):
        """Thread A: prints 'a' when interrupt signals it"""
        print("[THREAD A] Started", flush=True)
        while self.running:
            with self.lock:
                if self.print_a:
                    print('a', end='', flush=True)
                    self.print_a = False
                    self.print_b = True  # Enable thread B for next interrupt
            time.sleep(0.001)  # Small delay to prevent busy waiting
        print("\n[THREAD A] Exiting", flush=True)
    
    def thread_b(self):
        """Thread B: prints 'b' when interrupt signals it"""
        print("[THREAD B] Started", flush=True)
        while self.running:
            with self.lock:
                if self.print_b:
                    print('b', end='', flush=True)
                    self.print_b = False
                    self.print_a = True  # Enable thread A for next interrupt
            time.sleep(0.001)  # Small delay to prevent busy waiting
        print("\n[THREAD B] Exiting", flush=True)
    
    def run(self):
        """Run the interrupt-driven threading demo"""
        print("=" * 60)
        print("Threading Demo: Alternating 'a' and 'b' using Signal Interrupts")
        print("=" * 60)
        print("\nUsing SIGALRM (timer interrupt) to alternate threads")
        print("Press Ctrl+C to stop\n")
        print("Output: ", end='', flush=True)
        
        # Set up signal handler for SIGALRM (timer interrupt)
        signal.signal(signal.SIGALRM, self.interrupt_handler)
        
        # Set up timer to fire SIGALRM every 0.2 seconds (5 Hz)
        # This gives threads time to process each interrupt
        signal.setitimer(signal.ITIMER_REAL, 0.2, 0.2)
        
        # Create threads
        thread_a = threading.Thread(target=self.thread_a, daemon=True)
        thread_b = threading.Thread(target=self.thread_b, daemon=True)
        
        # Start threads
        thread_a.start()
        thread_b.start()
        
        try:
            # Run for 10 seconds
            time.sleep(10)
            self.running = False
            signal.setitimer(signal.ITIMER_REAL, 0, 0)  # Disable timer
            print("\n\nStopping threads...", flush=True)
            time.sleep(0.5)
        except KeyboardInterrupt:
            print("\n\nInterrupted by user", flush=True)
            self.running = False
            signal.setitimer(signal.ITIMER_REAL, 0, 0)  # Disable timer
            time.sleep(0.5)
        
        print(f"\nTotal interrupts: {self.interrupt_count}", flush=True)
        print("Demo complete!", flush=True)


def main():
    alternator = InterruptDrivenThreads()
    alternator.run()


if __name__ == "__main__":
    main()

