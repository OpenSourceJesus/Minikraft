#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

// Regular bools - addressable, fast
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

// Bitfields - compact, but not individually addressable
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

void demonstrate_addressability() {
    printf("=== Addressability Demo ===\n");
    
    struct regular_flags reg;
    reg.flag1 = true;
    
    // This works - can take address
    bool *ptr = &reg.flag1;
    printf("Regular bool address: %p\n", (void*)ptr);
    printf("Can modify via pointer: %s\n", *ptr ? "true" : "false");
    
    struct bitfield_flags bf;
    bf.flag1 = 1;
    
    // This would NOT work - cannot take address of bitfield
    // unsigned int *ptr2 = &bf.flag1;  // ERROR!
    printf("Bitfield: cannot take address (commented out)\n");
    printf("\n");
}

void demonstrate_size() {
    printf("=== Size Comparison ===\n");
    printf("sizeof(struct regular_flags): %zu bytes\n", 
           sizeof(struct regular_flags));
    printf("sizeof(struct bitfield_flags): %zu bytes\n", 
           sizeof(struct bitfield_flags));
    printf("Memory saved with bitfields: %zu bytes\n",
           sizeof(struct regular_flags) - sizeof(struct bitfield_flags));
    printf("\n");
}

void demonstrate_performance() {
    printf("=== Performance Comparison ===\n");
    
    struct regular_flags reg = {0};
    struct bitfield_flags bf = {0};
    
    const int iterations = 100000000;
    clock_t start, end;
    
    // Regular bool access
    start = clock();
    for (int i = 0; i < iterations; i++) {
        reg.flag1 = true;
        reg.flag2 = false;
        bool val = reg.flag1;
        (void)val;  // Prevent optimization
    }
    end = clock();
    double regular_time = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    // Bitfield access
    start = clock();
    for (int i = 0; i < iterations; i++) {
        bf.flag1 = 1;
        bf.flag2 = 0;
        unsigned int val = bf.flag1;
        (void)val;  // Prevent optimization
    }
    end = clock();
    double bitfield_time = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    printf("Regular bool access: %.6f seconds\n", regular_time);
    printf("Bitfield access: %.6f seconds\n", bitfield_time);
    printf("Bitfield overhead: %.2fx slower\n", bitfield_time / regular_time);
    printf("\n");
}

int main() {
    demonstrate_addressability();
    demonstrate_size();
    demonstrate_performance();
    
    printf("=== Key Takeaway ===\n");
    printf("Compilers can't auto-convert bool to bitfields because:\n");
    printf("1. bool must be addressable (can't take & of bitfield)\n");
    printf("2. Would break ABI compatibility\n");
    printf("3. Bitfield access is slower\n");
    printf("4. Would violate C/C++ standards\n");
    
    return 0;
}



