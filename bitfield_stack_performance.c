#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include <string.h>

// Regular bools - 8 bytes on stack
struct regular_flags {
    bool flag1;
    bool flag2;
    bool flag3;
    bool flag4;
    bool flag5;
    bool flag6;
    bool flag7;
    bool flag8;
};

// Bitfields - 4 bytes on stack
struct bitfield_flags {
    unsigned int flag1 : 1;
    unsigned int flag2 : 1;
    unsigned int flag3 : 1;
    unsigned int flag4 : 1;
    unsigned int flag5 : 1;
    unsigned int flag6 : 1;
    unsigned int flag7 : 1;
    unsigned int flag8 : 1;
};

// Function that uses stack (passes by value)
void use_regular_flags(struct regular_flags f) {
    volatile bool result = f.flag1 && f.flag2 && f.flag3;
    (void)result;  // Prevent optimization
}

void use_bitfield_flags(struct bitfield_flags f) {
    volatile unsigned int result = f.flag1 & f.flag2 & f.flag3;
    (void)result;  // Prevent optimization
}

// Function that accesses flags (simulates real usage)
void access_regular_flags(struct regular_flags *f) {
    f->flag1 = true;
    f->flag2 = false;
    bool val = f->flag1;
    (void)val;
}

void access_bitfield_flags(struct bitfield_flags *f) {
    f->flag1 = 1;
    f->flag2 = 0;
    unsigned int val = f->flag1;
    (void)val;
}

void benchmark_stack_usage() {
    printf("=== Stack Usage Comparison ===\n");
    printf("Regular struct size: %zu bytes (stack usage)\n", 
           sizeof(struct regular_flags));
    printf("Bitfield struct size: %zu bytes (stack usage)\n", 
           sizeof(struct bitfield_flags));
    printf("Stack saved: %zu bytes\n",
           sizeof(struct regular_flags) - sizeof(struct bitfield_flags));
    printf("\n");
    
    const int iterations = 10000000;
    clock_t start, end;
    
    // Test: Passing by value (uses stack)
    printf("=== Passing by Value (Stack Usage) ===\n");
    
    struct regular_flags reg = {true, false, true, false, true, false, true, false};
    start = clock();
    for (int i = 0; i < iterations; i++) {
        use_regular_flags(reg);  // Passes 8 bytes on stack
    }
    end = clock();
    double regular_stack_time = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    struct bitfield_flags bf = {1, 0, 1, 0, 1, 0, 1, 0};
    start = clock();
    for (int i = 0; i < iterations; i++) {
        use_bitfield_flags(bf);  // Passes 4 bytes on stack
    }
    end = clock();
    double bitfield_stack_time = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    printf("Regular (8 bytes on stack): %.6f seconds\n", regular_stack_time);
    printf("Bitfield (4 bytes on stack): %.6f seconds\n", bitfield_stack_time);
    printf("Difference: %.2f%% %s\n", 
           ((bitfield_stack_time - regular_stack_time) / regular_stack_time) * 100,
           bitfield_stack_time < regular_stack_time ? "faster" : "slower");
    printf("\n");
}

void benchmark_access_speed() {
    printf("=== Memory Access Speed ===\n");
    
    struct regular_flags reg = {0};
    struct bitfield_flags bf = {0};
    
    const int iterations = 100000000;
    clock_t start, end;
    
    // Regular bool access
    start = clock();
    for (int i = 0; i < iterations; i++) {
        reg.flag1 = true;
        reg.flag2 = false;
        reg.flag3 = true;
        bool val1 = reg.flag1;
        bool val2 = reg.flag2;
        (void)val1; (void)val2;
    }
    end = clock();
    double regular_access_time = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    // Bitfield access
    start = clock();
    for (int i = 0; i < iterations; i++) {
        bf.flag1 = 1;
        bf.flag2 = 0;
        bf.flag3 = 1;
        unsigned int val1 = bf.flag1;
        unsigned int val2 = bf.flag2;
        (void)val1; (void)val2;
    }
    end = clock();
    double bitfield_access_time = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    printf("Regular bool access: %.6f seconds\n", regular_access_time);
    printf("Bitfield access: %.6f seconds\n", bitfield_access_time);
    printf("Bitfield is %.2fx %s\n", 
           bitfield_access_time / regular_access_time,
           bitfield_access_time > regular_access_time ? "slower" : "faster");
    printf("\n");
}

void benchmark_pointer_access() {
    printf("=== Pointer Access (No Stack Copy) ===\n");
    
    struct regular_flags reg = {0};
    struct bitfield_flags bf = {0};
    
    const int iterations = 100000000;
    clock_t start, end;
    
    // Regular bool via pointer
    start = clock();
    for (int i = 0; i < iterations; i++) {
        access_regular_flags(&reg);
    }
    end = clock();
    double regular_ptr_time = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    // Bitfield via pointer
    start = clock();
    for (int i = 0; i < iterations; i++) {
        access_bitfield_flags(&bf);
    }
    end = clock();
    double bitfield_ptr_time = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    printf("Regular bool (pointer): %.6f seconds\n", regular_ptr_time);
    printf("Bitfield (pointer): %.6f seconds\n", bitfield_ptr_time);
    printf("Bitfield is %.2fx %s\n", 
           bitfield_ptr_time / regular_ptr_time,
           bitfield_ptr_time > regular_ptr_time ? "slower" : "faster");
    printf("\n");
}

void demonstrate_cache_effects() {
    printf("=== Cache Locality Consideration ===\n");
    printf("Smaller structs (bitfields) can improve cache usage:\n");
    printf("- More structs fit in cache line (typically 64 bytes)\n");
    printf("- Better spatial locality\n");
    printf("- BUT: Slower individual access negates this benefit\n");
    printf("\n");
    printf("Cache line can hold:\n");
    printf("- %zu regular structs (vs %zu bitfield structs)\n",
           64 / sizeof(struct regular_flags),
           64 / sizeof(struct bitfield_flags));
    printf("More structs per cache line = better cache efficiency\n");
    printf("BUT: Slower access operations usually dominate\n");
    printf("\n");
}

int main() {
    printf("========================================\n");
    printf("Bitfield vs Regular Bool Performance\n");
    printf("Stack Usage vs Access Speed Trade-off\n");
    printf("========================================\n\n");
    
    benchmark_stack_usage();
    benchmark_access_speed();
    benchmark_pointer_access();
    demonstrate_cache_effects();
    
    printf("=== Conclusion ===\n");
    printf("Less stack usage does NOT make bitfields faster:\n");
    printf("1. Stack push/pop is very fast (usually 1-2 cycles)\n");
    printf("2. Bitfield access requires multiple operations (masking, shifting)\n");
    printf("3. The access overhead dominates over stack savings\n");
    printf("4. Modern CPUs have large stacks and efficient push/pop\n");
    printf("\n");
    printf("Bitfields are better for:\n");
    printf("✓ Memory-constrained systems (embedded)\n");
    printf("✓ When you have MANY flags (hundreds)\n");
    printf("✓ When memory bandwidth is the bottleneck\n");
    printf("\n");
    printf("Regular bools are better for:\n");
    printf("✓ Performance-critical code\n");
    printf("✓ When you need addressability\n");
    printf("✓ When you have few flags\n");
    
    return 0;
}



