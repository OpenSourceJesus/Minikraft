#!/usr/bin/env python3
"""
Threading demonstration script that prints 'a' and 'b' on separate threads,
alternating using a timer interrupt mechanism (simulated via signal handler).
"""

import threading
import signal
import sys
import time

class ThreadAlternator:
    def __init__(self):
        self.lock = threading.Lock()
        self.print_a = True
        self.print_b = False
        self.running = True
        self.interrupt_flag = threading.Event()
        
    def timer_interrupt_handler(self, signum, frame):
        """Signal handler (simulates hardware interrupt)"""
        self.interrupt_flag.set()
    
    def thread_a(self):
        """Thread A: prints 'a'"""
        print("[THREAD A] Started", flush=True)
        while self.running:
            # Wait for interrupt signal
            if self.interrupt_flag.wait(timeout=0.1):
                self.interrupt_flag.clear()
                with self.lock:
                    if self.print_a:
                        print('a', end='', flush=True)
                        self.print_a = False
                        self.print_b = True
            time.sleep(0.01)  # Small delay
        print("\n[THREAD A] Exiting", flush=True)
    
    def thread_b(self):
        """Thread B: prints 'b'"""
        print("[THREAD B] Started", flush=True)
        while self.running:
            # Wait for interrupt signal
            if self.interrupt_flag.wait(timeout=0.1):
                self.interrupt_flag.clear()
                with self.lock:
                    if self.print_b:
                        print('b', end='', flush=True)
                        self.print_b = False
                        self.print_a = True
            time.sleep(0.01)  # Small delay
        print("\n[THREAD B] Exiting", flush=True)
    
    def timer_thread(self):
        """Timer thread: sends interrupt signals periodically"""
        print("[TIMER] Started (sending interrupts at ~10 Hz)", flush=True)
        while self.running:
            time.sleep(0.1)  # ~10 Hz
            self.interrupt_flag.set()
    
    def run(self):
        """Run the threading demo"""
        print("=" * 50)
        print("Threading Demo: Alternating 'a' and 'b'")
        print("=" * 50)
        print("\nUsing timer-based interrupts to alternate threads")
        print("Press Ctrl+C to stop\n")
        print("Output: ", end='', flush=True)
        
        # Create threads
        thread_a = threading.Thread(target=self.thread_a, daemon=True)
        thread_b = threading.Thread(target=self.thread_b, daemon=True)
        timer = threading.Thread(target=self.timer_thread, daemon=True)
        
        # Start threads
        timer.start()
        thread_a.start()
        thread_b.start()
        
        try:
            # Run for 10 seconds
            time.sleep(10)
            self.running = False
            print("\n\nStopping threads...", flush=True)
            time.sleep(0.5)
        except KeyboardInterrupt:
            print("\n\nInterrupted by user", flush=True)
            self.running = False
            time.sleep(0.5)
        
        print("\nDemo complete!", flush=True)


def main():
    alternator = ThreadAlternator()
    alternator.run()


if __name__ == "__main__":
    main()

