#!/usr/bin/env python3
"""
Benchmark two executables and visualize results using matplotlib.
Self-contained script with inline C, C++, and x86-64 assembly code.
"""

import subprocess
import time
import statistics
import matplotlib.pyplot as plt
import sys
import os
import tempfile
import atexit

# Inline C source code
# Using array to force memory access - compiler can't pack into single register
C_SOURCE_CODE = """#include <stdio.h>
#include <stdbool.h>

int main() {
    // Use array to force memory storage - compiler can't optimize to single register
    bool bools[26] = {false};
    
    const long long iterations = 1000000000LL; // 1 billion iterations
    
    for (long long iter = 0; iter < iterations; iter++) {
        // Simple toggle operations, but array indexing forces memory access
        bools[0] = !bools[0];  // a
        bools[1] = !bools[1];  // b
        bools[2] = !bools[2];  // c
        bools[3] = !bools[3];  // d
        bools[4] = !bools[4];  // e
        bools[5] = !bools[5];  // f
        bools[6] = !bools[6];  // g
        bools[7] = !bools[7];  // h
        bools[8] = !bools[8];  // i
        bools[9] = !bools[9];  // j
        bools[10] = !bools[10]; // k
        bools[11] = !bools[11]; // l
        bools[12] = !bools[12]; // m
        bools[13] = !bools[13]; // n
        bools[14] = !bools[14]; // o
        bools[15] = !bools[15]; // p
        bools[16] = !bools[16]; // q
        bools[17] = !bools[17]; // r
        bools[18] = !bools[18]; // s
        bools[19] = !bools[19]; // t
        bools[20] = !bools[20]; // u
        bools[21] = !bools[21]; // v
        bools[22] = !bools[22]; // w
        bools[23] = !bools[23]; // x
        bools[24] = !bools[24]; // y
        bools[25] = !bools[25]; // z
    }
    
    // Prevent compiler from optimizing away the loop
    printf("Final: a=%d b=%d c=%d\\n", bools[0], bools[1], bools[2]);
    return 0;
}
"""

# Inline C++ source code
# Using array to force memory access - compiler can't pack into single register
CPP_SOURCE_CODE = """#include <iostream>

int main() {
    // Use array to force memory storage - compiler can't optimize to single register
    bool bools[26] = {false};
    
    const long long iterations = 1000000000LL; // 1 billion iterations
    
    for (long long iter = 0; iter < iterations; iter++) {
        // Simple toggle operations, but array indexing forces memory access
        bools[0] = !bools[0];  // a
        bools[1] = !bools[1];  // b
        bools[2] = !bools[2];  // c
        bools[3] = !bools[3];  // d
        bools[4] = !bools[4];  // e
        bools[5] = !bools[5];  // f
        bools[6] = !bools[6];  // g
        bools[7] = !bools[7];  // h
        bools[8] = !bools[8];  // i
        bools[9] = !bools[9];  // j
        bools[10] = !bools[10]; // k
        bools[11] = !bools[11]; // l
        bools[12] = !bools[12]; // m
        bools[13] = !bools[13]; // n
        bools[14] = !bools[14]; // o
        bools[15] = !bools[15]; // p
        bools[16] = !bools[16]; // q
        bools[17] = !bools[17]; // r
        bools[18] = !bools[18]; // s
        bools[19] = !bools[19]; // t
        bools[20] = !bools[20]; // u
        bools[21] = !bools[21]; // v
        bools[22] = !bools[22]; // w
        bools[23] = !bools[23]; // x
        bools[24] = !bools[24]; // y
        bools[25] = !bools[25]; // z
    }
    
    // Prevent compiler from optimizing away the loop
    std::cout << "Final: a=" << bools[0] << " b=" << bools[1] << " c=" << bools[2] << std::endl;
    return 0;
}
"""

# Inline x86-64 assembly source code (AT&T syntax)
# Efficiently toggles all 26 booleans using packed register
# All 26 booleans packed in %r8 (bits 0-25) - no stack memory access needed!
# Single XOR instruction toggles all bits at once!
ASM_SOURCE_CODE = """.section .data
format_str: .string "Final: a=%d b=%d c=%d\\n"

.section .text
.globl main
.type main, @function
main:
    pushq %rbp
    movq %rsp, %rbp
    
    # Pack all 26 booleans (a-z) into %r8 register (bits 0-25)
    # This avoids stack memory access - all operations stay in registers
    movq $0, %r8               # Initialize all booleans to false (0)
    
    # Mask with all 26 bits set (0x3FFFFFF = bits 0-25 all set to 1)
    movq $0x3FFFFFF, %r9       # Load mask once before loop
    
    # Initialize loop counter
    movq $0, %rcx              # iter = 0
    movq $1000000000, %rdx     # iterations = 1000000000
    
loop_start:
    # Check if iter < iterations
    cmpq %rdx, %rcx
    jge loop_end
    
    # Toggle all 26 booleans at once with a single XOR operation!
    # This is MUCH faster than accessing memory 26 times like C/C++ does
    xorq %r9, %r8              # Toggle bits 0-25 (all 26 booleans)
    
    # iter++
    incq %rcx
    jmp loop_start
    
loop_end:
    # Extract bits for printf: shift right to get bit into LSB, mask with 1
    movq %r8, %r9              # temp: copy boolean register
    andq $1, %r9               # extract bit 0 (a)
    movq %r9, %rsi             # a -> %rsi (2nd arg)
    
    movq %r8, %r9              # temp: copy boolean register
    shrq $1, %r9               # shift right to get bit 1 into LSB
    andq $1, %r9               # extract bit 1 (b)
    movq %r9, %rdx             # b -> %rdx (3rd arg)
    
    movq %r8, %r9              # temp: copy boolean register
    shrq $2, %r9               # shift right to get bit 2 into LSB
    andq $1, %r9               # extract bit 2 (c)
    movq %r9, %rcx             # c -> %rcx (4th arg, will be clobbered)
    
    # Call printf("Final: a=%d b=%d c=%d\\n", a, b, c)
    leaq format_str(%rip), %rdi  # format string (1st arg)
    xorq %rax, %rax              # Clear %al for variadic functions
    call printf@PLT
    
    # Return 0
    movq $0, %rax
    movq %rbp, %rsp
    popq %rbp
    ret
.size main, .-main
"""

# Track temporary files for cleanup
_temp_files = []
_temp_dirs = []

def cleanup_temp_files():
    """Clean up temporary files and directories."""
    for f in _temp_files:
        try:
            if os.path.exists(f):
                os.remove(f)
        except:
            pass
    for d in _temp_dirs:
        try:
            if os.path.exists(d):
                import shutil
                shutil.rmtree(d)
        except:
            pass

atexit.register(cleanup_temp_files)

def run_executable(executable_path, num_runs=10):
    """
    Run an executable multiple times and collect execution times.
    
    Args:
        executable_path: Path to the executable
        num_runs: Number of times to run the executable
    
    Returns:
        List of execution times in seconds
    """
    times = []
    
    if not os.path.exists(executable_path):
        print(f"Error: Executable '{executable_path}' not found!")
        return None
    
    print(f"Benchmarking {executable_path} ({num_runs} runs)...")
    
    for i in range(num_runs):
        start_time = time.perf_counter()
        
        try:
            result = subprocess.run(
                [executable_path],
                capture_output=True,
                text=True,
                timeout=300  # 5 minute timeout
            )
            
            end_time = time.perf_counter()
            elapsed = end_time - start_time
            times.append(elapsed)
            
            if result.returncode != 0:
                print(f"  Warning: Run {i+1} returned non-zero exit code")
            
        except subprocess.TimeoutExpired:
            print(f"  Error: Run {i+1} timed out")
            continue
        except Exception as e:
            print(f"  Error: Run {i+1} failed: {e}")
            continue
    
    return times

def create_temp_source_file(source_code, extension):
    """
    Create a temporary source file from inline code.
    
    Args:
        source_code: Source code as string
        extension: File extension ('.c', '.cpp', or '.s')
    
    Returns:
        Path to temporary source file
    """
    fd, temp_file = tempfile.mkstemp(suffix=extension, text=True)
    try:
        with os.fdopen(fd, 'w') as f:
            f.write(source_code)
        _temp_files.append(temp_file)
        return temp_file
    except Exception as e:
        os.close(fd)
        if os.path.exists(temp_file):
            os.remove(temp_file)
        raise e

def compile_source(source_file, output_name):
    """
    Compile a C, C++, or assembly source file.
    
    Args:
        source_file: Path to source file
        output_name: Name of output executable
    
    Returns:
        Path to compiled executable, or None if compilation failed
    """
    if not os.path.exists(source_file):
        print(f"Error: Source file '{source_file}' not found!")
        return None
    
    print(f"Compiling {source_file}...")
    
    if source_file.endswith('.c'):
        # Use -O1 to optimize but prevent loop elimination optimization
        # -fno-tree-loop-optimize prevents the compiler from optimizing away the loop
        cmd = ['gcc', '-O1', '-fno-tree-loop-optimize', source_file, '-o', output_name]
    elif source_file.endswith('.cpp') or source_file.endswith('.cxx'):
        # Use -O1 to optimize but prevent loop elimination optimization
        cmd = ['g++', '-O1', '-fno-tree-loop-optimize', source_file, '-o', output_name]
    elif source_file.endswith('.s') or source_file.endswith('.S'):
        # Assembly files: use gcc to assemble and link (it calls as and ld)
        cmd = ['gcc', source_file, '-o', output_name]
    else:
        print(f"Error: Unknown file type for {source_file}")
        return None
    
    try:
        result = subprocess.run(cmd, capture_output=True, text=True)
        if result.returncode != 0:
            print(f"Compilation failed: {result.stderr}")
            return None
        # Convert to absolute path so it can be found when executed
        abs_output_path = os.path.abspath(output_name)
        print(f"  Successfully compiled to {abs_output_path}")
        _temp_files.append(abs_output_path)  # Track for cleanup
        return abs_output_path
    except Exception as e:
        print(f"Compilation error: {e}")
        return None


def plot_results(times_list, labels_list, output_file='benchmark_results_2.png'):
    """
    Create a visualization comparing the benchmark results.
    
    Args:
        times_list: List of lists, where each inner list contains execution times for one executable
        labels_list: List of labels for each executable
        output_file: Output filename for the plot
    """
    num_datasets = len(times_list)
    if num_datasets != len(labels_list):
        raise ValueError("times_list and labels_list must have the same length")
    if num_datasets < 2:
        raise ValueError("Need at least 2 datasets to compare")
    
    fig, axes = plt.subplots(2, 2, figsize=(12, 10))
    fig.suptitle('Executable Benchmark Comparison', fontsize=16, fontweight='bold')
    
    # Calculate statistics for all datasets
    all_stats = []
    for times in times_list:
        stats = {
            'mean': statistics.mean(times),
            'median': statistics.median(times),
            'stdev': statistics.stdev(times) if len(times) > 1 else 0,
            'min': min(times),
            'max': max(times)
        }
        all_stats.append(stats)
    
    # Define colors for up to 3 datasets (can be extended)
    colors = ['lightblue', 'lightcoral', 'lightgreen']
    plot_colors = ['blue', 'red', 'green']
    markers = ['o', 's', '^']
    
    # Plot 1: Box plot comparison
    ax1 = axes[0, 0]
    bp = ax1.boxplot(times_list, labels=labels_list, patch_artist=True)
    for i, patch in enumerate(bp['boxes']):
        patch.set_facecolor(colors[i % len(colors)])
    ax1.set_ylabel('Execution Time (seconds)')
    ax1.set_title('Execution Time Distribution')
    ax1.grid(True, alpha=0.3)
    
    # Plot 2: Bar chart of means
    ax2 = axes[0, 1]
    means = [stats['mean'] for stats in all_stats]
    bars = ax2.bar(labels_list, means, color=[colors[i % len(colors)] for i in range(num_datasets)], 
                    alpha=0.7, edgecolor='black')
    ax2.set_ylabel('Mean Execution Time (seconds)')
    ax2.set_title('Mean Execution Time Comparison')
    ax2.grid(True, alpha=0.3, axis='y')
    
    # Add value labels on bars
    for bar, mean in zip(bars, means):
        height = bar.get_height()
        ax2.text(bar.get_x() + bar.get_width()/2., height,
                f'{mean:.4f}s',
                ha='center', va='bottom')
    
    # Plot 3: Line plot of individual runs
    ax3 = axes[1, 0]
    for i, (times, label) in enumerate(zip(times_list, labels_list)):
        ax3.plot(range(1, len(times) + 1), times, 
                marker=markers[i % len(markers)], 
                linestyle='-',
                label=label, 
                color=plot_colors[i % len(plot_colors)], 
                alpha=0.7)
    ax3.set_xlabel('Run Number')
    ax3.set_ylabel('Execution Time (seconds)')
    ax3.set_title('Execution Time per Run')
    ax3.legend()
    ax3.grid(True, alpha=0.3)
    
    # Plot 4: Statistics table
    ax4 = axes[1, 1]
    ax4.axis('off')
    
    # Create statistics table
    table_data = [['Statistic'] + labels_list]
    table_data.append(['Mean'] + [f"{stats['mean']:.6f}s" for stats in all_stats])
    table_data.append(['Median'] + [f"{stats['median']:.6f}s" for stats in all_stats])
    table_data.append(['Std Dev'] + [f"{stats['stdev']:.6f}s" for stats in all_stats])
    table_data.append(['Min'] + [f"{stats['min']:.6f}s" for stats in all_stats])
    table_data.append(['Max'] + [f"{stats['max']:.6f}s" for stats in all_stats])
    
    # Calculate column widths dynamically
    num_cols = len(table_data[0])
    col_width = 0.9 / num_cols
    col_widths = [0.25] + [col_width] * (num_cols - 1)
    
    table = ax4.table(cellText=table_data[1:], colLabels=table_data[0],
                     cellLoc='center', loc='center',
                     colWidths=col_widths)
    table.auto_set_font_size(False)
    table.set_fontsize(9)
    table.scale(1, 2)
    
    # Style header row
    for i in range(num_cols):
        table[(0, i)].set_facecolor('#40466e')
        table[(0, i)].set_text_props(weight='bold', color='white')
    
    ax4.set_title('Statistics Summary', pad=20)
    
    plt.tight_layout()
    plt.savefig(output_file, dpi=150, bbox_inches='tight')
    print(f"\nResults saved to {output_file}")
    
    # Print summary to console
    print("\n" + "="*60)
    print("BENCHMARK SUMMARY")
    print("="*60)
    for i, (label, stats) in enumerate(zip(labels_list, all_stats)):
        print(f"{label}:")
        print(f"  Mean:   {stats['mean']:.6f}s")
        print(f"  Median: {stats['median']:.6f}s")
        print(f"  StdDev: {stats['stdev']:.6f}s")
        print(f"  Range:  {stats['min']:.6f}s - {stats['max']:.6f}s")
        if i < len(labels_list) - 1:
            print()
    
    # Compare all pairs
    print("\nSpeedup comparisons:")
    for i in range(num_datasets):
        for j in range(i + 1, num_datasets):
            speedup = all_stats[i]['mean'] / all_stats[j]['mean']
            if speedup > 1:
                print(f"  {labels_list[j]} is {speedup:.2f}x faster than {labels_list[i]}")
            else:
                print(f"  {labels_list[i]} is {1/speedup:.2f}x faster than {labels_list[j]}")
    print("="*60)

def main():
    num_runs = 10
    
    # If no arguments provided, use inline C, C++, and Assembly code
    if len(sys.argv) == 1:
        print("No arguments provided. Using inline C, C++, and Assembly code...")
        print("Creating temporary source files...")
        
        # Create temporary source files from inline code
        c_source = create_temp_source_file(C_SOURCE_CODE, '.c')
        cpp_source = create_temp_source_file(CPP_SOURCE_CODE, '.cpp')
        asm_source = create_temp_source_file(ASM_SOURCE_CODE, '.s')
        
        # Compile them
        exe1_path = compile_source(c_source, 'simple_loop_c')
        if not exe1_path:
            sys.exit(1)
        
        exe2_path = compile_source(cpp_source, 'simple_loop_cpp')
        if not exe2_path:
            sys.exit(1)
        
        exe3_path = compile_source(asm_source, 'simple_loop_asm')
        if not exe3_path:
            sys.exit(1)
        
        labels = ["C", "C++", "Assembly"]
        exe_paths = [exe1_path, exe2_path, exe3_path]
    
    elif len(sys.argv) < 3:
        print("Usage: python3 benchmark_executables.py [executable1] [executable2] [label1] [label2]")
        print("\nRun without arguments to use inline C, C++, and Assembly code:")
        print("  python3 benchmark_executables.py")
        print("\nOr provide source files to compile:")
        print("  python3 benchmark_executables.py simple_loop.c simple_loop.cpp")
        print("  python3 benchmark_executables.py simple_loop.c simple_loop.s")
        print("\nOr provide executables directly:")
        print("  python3 benchmark_executables.py ./simple_loop_c ./simple_loop_cpp")
        sys.exit(1)
    
    else:
        exe1_path = sys.argv[1]
        exe2_path = sys.argv[2]
        label1 = sys.argv[3] if len(sys.argv) > 3 else os.path.basename(exe1_path)
        label2 = sys.argv[4] if len(sys.argv) > 4 else os.path.basename(exe2_path)
        
        # Check if inputs are source files that need compilation
        if exe1_path.endswith(('.c', '.cpp', '.cxx', '.s', '.S')):
            exe1_compiled = compile_source(exe1_path, 'simple_loop_c')
            if exe1_compiled:
                exe1_path = exe1_compiled
                label1 = os.path.splitext(os.path.basename(exe1_path))[0]
        
        if exe2_path.endswith(('.c', '.cpp', '.cxx', '.s', '.S')):
            exe2_compiled = compile_source(exe2_path, 'simple_loop_cpp')
            if exe2_compiled:
                exe2_path = exe2_compiled
                label2 = os.path.splitext(os.path.basename(exe2_path))[0]
        
        labels = [label1, label2]
        exe_paths = [exe1_path, exe2_path]
    
    # Benchmark all executables
    times_list = []
    for exe_path in exe_paths:
        times = run_executable(exe_path, num_runs)
        if times is None:
            sys.exit(1)
        if not times:
            print(f"Error: No valid timing data collected for {exe_path}")
            sys.exit(1)
        times_list.append(times)
    
    # Create visualization
    plot_results(times_list, labels)

if __name__ == '__main__':
    main()

