#include <stdio.h>

int main() {
    long long sum = 0;
    const long long iterations = 1000000000LL; // 1 billion iterations
    
    for (long long i = 0; i < iterations; i++) {
        sum += i;
    }
    
    // Prevent compiler from optimizing away the loop
    printf("Sum: %lld\n", sum);
    return 0;
}



