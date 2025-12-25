#!/usr/bin/env python3
"""
Benchmark script comparing regular memory-to-register loads vs SIMD register preload vs FPU loads.
Compiles three executables and benchmarks them with matplotlib visualization.
"""

import subprocess
import time
import statistics
import matplotlib.pyplot as plt
import sys
import os
import tempfile
import atexit
import shutil

# C source code for regular memory-to-register loads
MEMORY_LOAD_SOURCE = """#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

#define ARRAY_SIZE 1024 * 1024 * 8  // 8MB of data
#define ITERATIONS 10

// Function that loads from memory into a general register
uint64_t load_from_memory(uint64_t* data, size_t size) {
    uint64_t sum = 0;
    for (size_t i = 0; i < size; i++) {
        // Load from memory into register
        uint64_t value = data[i];
        // Do some work with the value
        sum += value;
    }
    return sum;
}

int main() {
    // Allocate and initialize data
    uint64_t* data = (uint64_t*)aligned_alloc(64, ARRAY_SIZE * sizeof(uint64_t));
    if (!data) {
        fprintf(stderr, "Failed to allocate memory\\n");
        return 1;
    }
    
    // Initialize with some values
    for (size_t i = 0; i < ARRAY_SIZE; i++) {
        data[i] = i;
    }
    
    // Benchmark
    clock_t start = clock();
    uint64_t total_sum = 0;
    
    for (int iter = 0; iter < ITERATIONS; iter++) {
        total_sum += load_from_memory(data, ARRAY_SIZE);
    }
    
    clock_t end = clock();
    double elapsed = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    printf("%.6f\\n", elapsed);
    printf("%lu\\n", total_sum);  // Prevent optimization
    
    free(data);
    return 0;
}
"""

# C source code for SIMD register preload
SIMD_PRELOAD_SOURCE = """#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>
#include <immintrin.h>  // For AVX/SSE intrinsics

#define ARRAY_SIZE 1024 * 1024 * 8  // 8MB of data
#define ITERATIONS 10
#define SIMD_CHUNK_SIZE 4096  // Process in chunks to show preload benefit

// Function that preloads data into SIMD registers, then transfers to general registers in a loop
uint64_t simd_preload_to_register(uint64_t* data, size_t size) {
    uint64_t sum = 0;
    
    // Process data in chunks to demonstrate preload benefit
    const size_t CHUNK_SIZE = 1024;  // Elements per chunk
    size_t num_chunks = (size + CHUNK_SIZE - 1) / CHUNK_SIZE;
    
    for (size_t chunk = 0; chunk < num_chunks; chunk++) {
        size_t chunk_start = chunk * CHUNK_SIZE;
        size_t chunk_end = (chunk_start + CHUNK_SIZE < size) ? 
                          chunk_start + CHUNK_SIZE : size;
        size_t chunk_size = chunk_end - chunk_start;
        size_t simd_count = chunk_size / 4;  // 4 uint64_t per AVX2 register
        
        // PRELOAD PHASE: Load chunk from memory into SIMD registers BEFORE the loop
        // Allocate aligned memory to store SIMD-loaded data temporarily
        // (In practice, this would stay in CPU SIMD registers, but we demonstrate the concept)
        __m256i simd_chunk[256];  // Max 1024 elements / 4 = 256 SIMD registers needed
        size_t simd_idx = 0;
        
        // Preload: Use SIMD instructions to load data from memory into SIMD registers
        // This benefits from wider memory loads (256 bits vs 64 bits per load)
        for (size_t i = 0; i < simd_count; i++) {
            size_t data_idx = chunk_start + i * 4;
            simd_chunk[simd_idx++] = _mm256_load_si256((__m256i*)(data + data_idx));
        }
        
        // MAIN LOOP: Transfer from preloaded SIMD registers to general registers
        // This loop extracts data from SIMD registers to general registers
        for (size_t i = 0; i < simd_idx; i++) {
            // Extract from SIMD register to general registers
            uint64_t extracted[4];
            _mm256_store_si256((__m256i*)extracted, simd_chunk[i]);
            
            // Use general registers (simulate work with the data)
            for (int j = 0; j < 4; j++) {
                sum += extracted[j];
            }
        }
        
        // Handle remaining elements in chunk that didn't fit in SIMD registers
        size_t processed = chunk_start + simd_idx * 4;
        for (size_t i = processed; i < chunk_end; i++) {
            sum += data[i];
        }
    }
    
    return sum;
}

int main() {
    // Allocate and initialize data (aligned to 32 bytes for AVX)
    uint64_t* data = (uint64_t*)aligned_alloc(32, ARRAY_SIZE * sizeof(uint64_t));
    if (!data) {
        fprintf(stderr, "Failed to allocate memory\\n");
        return 1;
    }
    
    // Initialize with some values
    for (size_t i = 0; i < ARRAY_SIZE; i++) {
        data[i] = i;
    }
    
    // Benchmark
    clock_t start = clock();
    uint64_t total_sum = 0;
    
    for (int iter = 0; iter < ITERATIONS; iter++) {
        total_sum += simd_preload_to_register(data, ARRAY_SIZE);
    }
    
    clock_t end = clock();
    double elapsed = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    printf("%.6f\\n", elapsed);
    printf("%lu\\n", total_sum);  // Prevent optimization
    
    free(data);
    return 0;
}
"""

# C source code for FPU (Floating Point Unit) loading
FPU_LOAD_SOURCE = """#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <math.h>

#define ARRAY_SIZE 1024 * 1024 * 8  // 8MB of data
#define ITERATIONS 10

// Function that loads from memory into FPU registers
double fpu_load_from_memory(double* data, size_t size) {
    double sum = 0.0;
    for (size_t i = 0; i < size; i++) {
        // Load from memory into FPU register (x87 or SSE floating-point)
        double value = data[i];
        // Do some work with the value (triggers FPU operations)
        sum += value;
    }
    return sum;
}

int main() {
    // Allocate and initialize floating-point data
    double* data = (double*)aligned_alloc(64, ARRAY_SIZE * sizeof(double));
    if (!data) {
        fprintf(stderr, "Failed to allocate memory\\n");
        return 1;
    }
    
    // Initialize with some values
    for (size_t i = 0; i < ARRAY_SIZE; i++) {
        data[i] = (double)i * 0.001;  // Use floating-point values
    }
    
    // Benchmark
    clock_t start = clock();
    double total_sum = 0.0;
    
    for (int iter = 0; iter < ITERATIONS; iter++) {
        total_sum += fpu_load_from_memory(data, ARRAY_SIZE);
    }
    
    clock_t end = clock();
    double elapsed = ((double)(end - start)) / CLOCKS_PER_SEC;
    
    printf("%.6f\\n", elapsed);
    printf("%.6f\\n", total_sum);  // Prevent optimization
    
    free(data);
    return 0;
}
"""

def compile_executable(source_code, output_name, compiler_flags):
    """Compile C source code to an executable."""
    # Create temporary C file
    c_file = f"{output_name}.c"
    exe_file = output_name
    
    try:
        # Write source code to file
        with open(c_file, 'w') as f:
            f.write(source_code)
        
        # Build compile command
        compile_cmd = [
            'gcc',
            '-O3',  # High optimization
            '-std=c11',
        ] + compiler_flags + [
            '-o', exe_file,
            c_file
        ]
        
        result = subprocess.run(
            compile_cmd,
            capture_output=True,
            text=True,
            check=False  # Don't raise exception, check manually
        )
        
        if result.returncode != 0:
            print(f"Compilation failed for {output_name}", file=sys.stderr)
            print(f"Command: {' '.join(compile_cmd)}", file=sys.stderr)
            print(f"STDERR: {result.stderr}", file=sys.stderr)
            print(f"STDOUT: {result.stdout}", file=sys.stderr)
            raise subprocess.CalledProcessError(result.returncode, compile_cmd, result.stdout, result.stderr)
        
        # Verify executable was created
        if not os.path.exists(exe_file):
            # List files in directory for debugging
            cwd = os.getcwd()
            try:
                dir_files = os.listdir(cwd)
            except:
                dir_files = []
            raise FileNotFoundError(
                f"Executable {exe_file} was not created after compilation "
                f"(cwd={cwd}, files={[f for f in dir_files if output_name in f]})"
            )
        
        return exe_file
        
    except subprocess.CalledProcessError as e:
        print(f"Compilation error for {output_name}:", file=sys.stderr)
        print(e.stderr, file=sys.stderr)
        raise
    except Exception as e:
        print(f"Error creating {output_name}: {e}", file=sys.stderr)
        raise

def benchmark_executable(exe_path, num_runs=10):
    """Benchmark an executable and return timing results."""
    # Verify file exists before benchmarking
    if not os.path.exists(exe_path):
        abs_path = os.path.abspath(exe_path)
        cwd = os.getcwd()
        raise FileNotFoundError(
            f"Executable {exe_path} (abs: {abs_path}) not found for benchmarking "
            f"(cwd={cwd}, exists={os.path.exists(exe_path)})"
        )
    
    times = []
    
    for _ in range(num_runs):
        start = time.perf_counter()
        result = subprocess.run(
            [exe_path],
            capture_output=True,
            text=True,
            check=True
        )
        end = time.perf_counter()
        elapsed = end - start
        times.append(elapsed)
    
    return times

def cleanup_files(*files):
    """Clean up temporary files."""
    for f in files:
        try:
            if os.path.isfile(f):
                os.remove(f)
        except Exception:
            pass

def main():
    print("Compiling executables...")
    
    # Clean up old files
    cleanup_files("memory_load", "memory_load.c", "simd_preload", "simd_preload.c", 
                  "fpu_load", "fpu_load.c")
    
    try:
        # Compile regular memory load executable
        print("  Compiling memory_load executable...")
        memory_exe = compile_executable(
            MEMORY_LOAD_SOURCE,
            "memory_load",
            ['-march=native', '-mno-avx2']  # Use native features but disable AVX2
        )
        # Convert to absolute path
        memory_exe = os.path.abspath(memory_exe)
        # Verify it exists
        if not os.path.exists(memory_exe):
            raise FileNotFoundError(f"Executable {memory_exe} does not exist after compilation (cwd={os.getcwd()})")
        print(f"    Verified: {memory_exe} exists ({os.path.getsize(memory_exe)} bytes)")
        
        # Compile SIMD preload executable
        print("  Compiling simd_preload executable...")
        simd_exe = compile_executable(
            SIMD_PRELOAD_SOURCE,
            "simd_preload",
            ['-march=native', '-mavx2']  # Use native features and enable AVX2
        )
        # Convert to absolute path
        simd_exe = os.path.abspath(simd_exe)
        # Verify it exists
        if not os.path.exists(simd_exe):
            raise FileNotFoundError(f"Executable {simd_exe} does not exist after compilation (cwd={os.getcwd()})")
        print(f"    Verified: {simd_exe} exists ({os.path.getsize(simd_exe)} bytes)")
        
        # Compile FPU load executable
        print("  Compiling fpu_load executable...")
        fpu_exe = compile_executable(
            FPU_LOAD_SOURCE,
            "fpu_load",
            ['-march=native', '-lm']  # Use native features and link math library
        )
        # Convert to absolute path
        fpu_exe = os.path.abspath(fpu_exe)
        # Verify it exists
        if not os.path.exists(fpu_exe):
            raise FileNotFoundError(f"Executable {fpu_exe} does not exist after compilation (cwd={os.getcwd()})")
        print(f"    Verified: {fpu_exe} exists ({os.path.getsize(fpu_exe)} bytes)")
        
        print("Benchmarking executables...")
        
        # Benchmark all three executables
        num_runs = 10
        print(f"  Running {num_runs} iterations of memory_load...")
        memory_times = benchmark_executable(memory_exe, num_runs)
        
        print(f"  Running {num_runs} iterations of simd_preload...")
        simd_times = benchmark_executable(simd_exe, num_runs)
        
        print(f"  Running {num_runs} iterations of fpu_load...")
        fpu_times = benchmark_executable(fpu_exe, num_runs)
        
        # Calculate statistics
        memory_mean = statistics.mean(memory_times)
        memory_stdev = statistics.stdev(memory_times) if len(memory_times) > 1 else 0
        simd_mean = statistics.mean(simd_times)
        simd_stdev = statistics.stdev(simd_times) if len(simd_times) > 1 else 0
        fpu_mean = statistics.mean(fpu_times)
        fpu_stdev = statistics.stdev(fpu_times) if len(fpu_times) > 1 else 0
        
        simd_speedup = memory_mean / simd_mean if simd_mean > 0 else 0
        fpu_speedup = memory_mean / fpu_mean if fpu_mean > 0 else 0
        
        print(f"\nResults:")
        print(f"  Memory Load:      {memory_mean:.6f} ± {memory_stdev:.6f} seconds")
        print(f"  SIMD Preload:     {simd_mean:.6f} ± {simd_stdev:.6f} seconds (speedup: {simd_speedup:.2f}x)")
        print(f"  FPU Load:         {fpu_mean:.6f} ± {fpu_stdev:.6f} seconds (speedup: {fpu_speedup:.2f}x)")
        
        # Create visualization
        print("\nCreating visualization...")
        fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(16, 6))
        
        # Bar chart comparing means
        categories = ['Memory Load', 'SIMD Preload', 'FPU Load']
        means = [memory_mean, simd_mean, fpu_mean]
        errors = [memory_stdev, simd_stdev, fpu_stdev]
        
        bars = ax1.bar(categories, means, yerr=errors, capsize=10, 
                       color=['#FF6B6B', '#4ECDC4', '#95E1D3'], alpha=0.7, edgecolor='black')
        ax1.set_ylabel('Time (seconds)', fontsize=12)
        ax1.set_title('Benchmark Comparison: Mean Execution Time', fontsize=14, fontweight='bold')
        ax1.grid(axis='y', alpha=0.3)
        
        # Add value labels on bars
        for bar, mean, err in zip(bars, means, errors):
            height = bar.get_height()
            ax1.text(bar.get_x() + bar.get_width()/2., height + err,
                    f'{mean:.4f}s', ha='center', va='bottom', fontsize=10)
        
        # Add speedup annotations
        speedup_text = f'SIMD Speedup: {simd_speedup:.2f}x\nFPU Speedup: {fpu_speedup:.2f}x'
        ax1.text(0.5, 0.95, speedup_text, 
                transform=ax1.transAxes, ha='center', va='top',
                bbox=dict(boxstyle='round', facecolor='wheat', alpha=0.5),
                fontsize=11, fontweight='bold')
        
        # Scatter plot of individual runs
        run_numbers = list(range(1, num_runs + 1))
        ax2.scatter(run_numbers, memory_times, label='Memory Load', 
                   alpha=0.6, s=100, color='#FF6B6B')
        ax2.scatter(run_numbers, simd_times, label='SIMD Preload', 
                   alpha=0.6, s=100, color='#4ECDC4', marker='^')
        ax2.scatter(run_numbers, fpu_times, label='FPU Load', 
                   alpha=0.6, s=100, color='#95E1D3', marker='s')
        
        # Add trend lines
        ax2.plot(run_numbers, [memory_mean] * num_runs, 
                '--', color='#FF6B6B', alpha=0.5, label=f'Memory Mean ({memory_mean:.4f}s)')
        ax2.plot(run_numbers, [simd_mean] * num_runs, 
                '--', color='#4ECDC4', alpha=0.5, label=f'SIMD Mean ({simd_mean:.4f}s)')
        ax2.plot(run_numbers, [fpu_mean] * num_runs, 
                '--', color='#95E1D3', alpha=0.5, label=f'FPU Mean ({fpu_mean:.4f}s)')
        
        ax2.set_xlabel('Run Number', fontsize=12)
        ax2.set_ylabel('Time (seconds)', fontsize=12)
        ax2.set_title('Individual Run Times', fontsize=14, fontweight='bold')
        ax2.legend(fontsize=9)
        ax2.grid(alpha=0.3)
        
        plt.tight_layout()
        
        # Save plot
        output_file = 'benchmark_memory_vs_simd.png'
        plt.savefig(output_file, dpi=150, bbox_inches='tight')
        print(f"  Saved plot to {output_file}")
        
        # Show plot
        plt.show()
        
    except Exception as e:
        print(f"Error: {e}", file=sys.stderr)
        import traceback
        traceback.print_exc(file=sys.stderr)
        sys.exit(1)
    
    finally:
        # Cleanup (use base names, not absolute paths)
        cleanup_files("memory_load", "memory_load.c", "simd_preload", "simd_preload.c",
                      "fpu_load", "fpu_load.c")

if __name__ == "__main__":
    main()

