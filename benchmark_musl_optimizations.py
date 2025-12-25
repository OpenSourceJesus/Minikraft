#!/usr/bin/env python3
"""
Benchmark script comparing optimized musl vs original musl.
Tests SIMD-optimized functions (memcmp, strcmp) and packed integer optimizations.
"""

import subprocess
import time
import statistics
import matplotlib.pyplot as plt
import sys
import os
import tempfile
import shutil
import atexit

# Test cases
TEST_CASES = {
    'memcmp': {
        'sizes': [64, 256, 1024, 4096, 16384, 65536],
        'iterations': 1000000,
        'description': 'Memory comparison'
    },
    'strcmp': {
        'sizes': [16, 64, 256, 1024],
        'iterations': 1000000,
        'description': 'String comparison'
    },
    'ctype': {
        'sizes': [1000, 10000, 100000, 1000000],
        'iterations': 1,
        'description': 'Character classification'
    }
}

def cleanup_dirs(*dirs):
    """Clean up temporary directories."""
    for d in dirs:
        try:
            if os.path.exists(d):
                shutil.rmtree(d)
        except:
            pass

atexit.register(cleanup_dirs, '/tmp/musl-original', '/tmp/musl-optimized')

def run_command(cmd, cwd=None, check=True, capture_output=True):
    """Run a shell command and return result."""
    try:
        result = subprocess.run(
            cmd,
            shell=True,
            cwd=cwd,
            capture_output=capture_output,
            text=True,
            check=check
        )
        return result
    except subprocess.CalledProcessError as e:
        print(f"Command failed: {cmd}")
        print(f"Error: {e.stderr}")
        return None

def backup_optimized_files(source_dir):
    """Backup optimized assembly files."""
    backup_dir = os.path.join(source_dir, '.optimized_backup')
    os.makedirs(backup_dir, exist_ok=True)
    
    optimized_files = [
        'src/string/x86_64/memcmp.s',
        'src/string/x86_64/strcmp.s'
    ]
    
    backed_up = []
    for rel_path in optimized_files:
        src_path = os.path.join(source_dir, rel_path)
        backup_path = os.path.join(backup_dir, os.path.basename(rel_path))
        
        if os.path.exists(src_path):
            shutil.copy2(src_path, backup_path)
            backed_up.append((src_path, backup_path))
    
    return backed_up

def restore_optimized_files(backed_up):
    """Restore optimized assembly files."""
    for src_path, backup_path in backed_up:
        if os.path.exists(backup_path):
            shutil.copy2(backup_path, src_path)

def disable_optimizations(source_dir):
    """Temporarily disable optimizations by renaming files."""
    disabled_files = []
    optimized_files = [
        'src/string/x86_64/memcmp.s',
        'src/string/x86_64/strcmp.s'
    ]
    
    for rel_path in optimized_files:
        src_path = os.path.join(source_dir, rel_path)
        disabled_path = src_path + '.disabled'
        
        if os.path.exists(src_path):
            shutil.move(src_path, disabled_path)
            disabled_files.append((src_path, disabled_path))
    
    return disabled_files

def enable_optimizations(disabled_files):
    """Re-enable optimizations by restoring files."""
    for src_path, disabled_path in disabled_files:
        if os.path.exists(disabled_path):
            shutil.move(disabled_path, src_path)

def build_musl(source_dir, install_prefix, build_label, use_optimizations=True):
    """Build musl from source."""
    print(f"\n{'='*60}")
    print(f"Building musl ({build_label})")
    print(f"{'='*60}")
    print(f"Source: {source_dir}")
    print(f"Install prefix: {install_prefix}")
    print(f"Optimizations: {'enabled' if use_optimizations else 'disabled'}")
    
    # Clean and configure
    if not os.path.exists(source_dir):
        print(f"Error: Source directory {source_dir} does not exist!")
        return False
    
    # Configure
    configure_cmd = f"./configure --prefix={install_prefix}"
    result = run_command(configure_cmd, cwd=source_dir)
    if not result:
        return False
    
    # Build
    build_cmd = "make clean && make -j$(nproc)"
    result = run_command(build_cmd, cwd=source_dir)
    if not result:
        return False
    
    # Install
    install_cmd = "make install"
    result = run_command(install_cmd, cwd=source_dir)
    if not result:
        return False
    
    print(f"✓ Successfully built and installed musl ({build_label})")
    return True

def create_test_program(test_name, test_size, iterations):
    """Create a test program for benchmarking."""
    
    if test_name == 'memcmp':
        return f"""#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

int main() {{
    const size_t size = {test_size};
    const int iterations = {iterations};
    
    char *buf1 = malloc(size);
    char *buf2 = malloc(size);
    
    if (!buf1 || !buf2) {{
        fprintf(stderr, "Memory allocation failed\\n");
        return 1;
    }}
    
    // Initialize buffers (different so memcmp has work to do)
    memset(buf1, 'a', size);
    memset(buf2, 'b', size);
    // Make last byte same so we compare almost everything
    buf1[size-1] = 'b';
    buf2[size-1] = 'b';
    
    clock_t start = clock();
    int sum = 0;
    for (int i = 0; i < iterations; i++) {{
        sum += memcmp(buf1, buf2, size);
    }}
    clock_t end = clock();
    
    double elapsed = ((double)(end - start)) / CLOCKS_PER_SEC;
    printf("%.9f\\n", elapsed);
    printf("%d\\n", sum);  // Prevent optimization
    
    free(buf1);
    free(buf2);
    return 0;
}}
"""
    
    elif test_name == 'strcmp':
        return f"""#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>

int main() {{
    const size_t size = {test_size};
    const int iterations = {iterations};
    
    char *str1 = malloc(size + 1);
    char *str2 = malloc(size + 1);
    
    if (!str1 || !str2) {{
        fprintf(stderr, "Memory allocation failed\\n");
        return 1;
    }}
    
    // Initialize strings (different so strcmp has work to do)
    memset(str1, 'a', size);
    memset(str2, 'b', size);
    str1[size] = '\\0';
    str2[size] = '\\0';
    // Make last char same so we compare almost everything
    str1[size-1] = 'b';
    str2[size-1] = 'b';
    
    clock_t start = clock();
    int sum = 0;
    for (int i = 0; i < iterations; i++) {{
        sum += strcmp(str1, str2);
    }}
    clock_t end = clock();
    
    double elapsed = ((double)(end - start)) / CLOCKS_PER_SEC;
    printf("%.9f\\n", elapsed);
    printf("%d\\n", sum);  // Prevent optimization
    
    free(str1);
    free(str2);
    return 0;
}}
"""
    
    elif test_name == 'ctype':
        return f"""#include <stdio.h>
#include <ctype.h>
#include <time.h>
#include <string.h>

int main() {{
    const int size = {test_size};
    const int iterations = {iterations};
    
    char *buf = malloc(size + 1);
    if (!buf) {{
        fprintf(stderr, "Memory allocation failed\\n");
        return 1;
    }}
    
    // Fill with mix of characters
    for (int i = 0; i < size; i++) {{
        buf[i] = (i % 256);
    }}
    buf[size] = '\\0';
    
    clock_t start = clock();
    int sum = 0;
    for (int iter = 0; iter < iterations; iter++) {{
        for (int i = 0; i < size; i++) {{
            sum += isalpha(buf[i]);
            sum += isdigit(buf[i]);
            sum += isspace(buf[i]);
            sum += isalnum(buf[i]);
        }}
    }}
    clock_t end = clock();
    
    double elapsed = ((double)(end - start)) / CLOCKS_PER_SEC;
    printf("%.9f\\n", elapsed);
    printf("%d\\n", sum);  // Prevent optimization
    
    free(buf);
    return 0;
}}
"""
    
    return None

def compile_test(test_program, output_name, musl_prefix):
    """Compile test program with musl."""
    # Create temporary source file
    fd, temp_file = tempfile.mkstemp(suffix='.c', text=True)
    try:
        with os.fdopen(fd, 'w') as f:
            f.write(test_program)
        
        # Try musl's gcc wrapper first (most reliable)
        musl_gcc = f"{musl_prefix}/bin/musl-gcc"
        if os.path.exists(musl_gcc):
            compile_cmd = f"{musl_gcc} -static -O2 -o {output_name} {temp_file}"
        else:
            # Fallback: use system gcc with musl paths
            # Check for musl library
            libc_a = f"{musl_prefix}/lib/libc.a"
            if os.path.exists(libc_a):
                compile_cmd = (
                    f"gcc -static -O2 -o {output_name} {temp_file} "
                    f"-L{musl_prefix}/lib -I{musl_prefix}/include "
                    f"-B{musl_prefix}/lib -Wl,--dynamic-linker={musl_prefix}/lib/ld-musl-x86_64.so.1"
                )
            else:
                # Last resort: try system gcc
                compile_cmd = f"gcc -static -O2 -o {output_name} {temp_file}"
        
        result = run_command(compile_cmd)
        if not result or not os.path.exists(output_name):
            if result:
                print(f"    Compilation output: {result.stdout}")
                print(f"    Compilation errors: {result.stderr}")
            return None
        
        return os.path.abspath(output_name)
    finally:
        try:
            os.unlink(temp_file)
        except:
            pass

def benchmark_executable(executable_path, num_runs=5):
    """Benchmark an executable multiple times."""
    if not os.path.exists(executable_path):
        return None
    
    times = []
    for _ in range(num_runs):
        start = time.perf_counter()
        result = subprocess.run(
            [executable_path],
            capture_output=True,
            text=True,
            timeout=60
        )
        end = time.perf_counter()
        
        if result.returncode == 0:
            try:
                # Parse time from output (first line)
                output_time = float(result.stdout.split('\n')[0])
                times.append(output_time)
            except:
                times.append(end - start)
        else:
            print(f"Warning: {executable_path} returned non-zero exit code")
    
    return times if times else None

def run_benchmarks(musl_prefix, label, test_cases):
    """Run all benchmarks for a musl version."""
    print(f"\n{'='*60}")
    print(f"Running benchmarks for {label}")
    print(f"{'='*60}")
    
    results = {}
    
    for test_name, test_config in test_cases.items():
        print(f"\nTesting {test_name} ({test_config['description']})...")
        test_results = {}
        
        for size in test_config['sizes']:
            print(f"  Size: {size}, Iterations: {test_config['iterations']}")
            
            # Create test program
            test_prog = create_test_program(test_name, size, test_config['iterations'])
            if not test_prog:
                continue
            
            # Compile
            exe_name = f"test_{test_name}_{size}_{label}"
            exe_path = compile_test(test_prog, exe_name, musl_prefix)
            
            if not exe_path:
                print(f"    ✗ Compilation failed")
                continue
            
            # Benchmark
            times = benchmark_executable(exe_path, num_runs=5)
            
            # Cleanup
            try:
                os.unlink(exe_path)
            except:
                pass
            
            if times:
                test_results[size] = {
                    'times': times,
                    'mean': statistics.mean(times),
                    'median': statistics.median(times),
                    'stdev': statistics.stdev(times) if len(times) > 1 else 0
                }
                print(f"    ✓ Mean: {test_results[size]['mean']:.6f}s")
            else:
                print(f"    ✗ Benchmark failed")
        
        results[test_name] = test_results
    
    return results

def plot_comparison(original_results, optimized_results, output_file='musl_optimization_benchmark.png'):
    """Create comparison plots."""
    fig, axes = plt.subplots(2, 2, figsize=(16, 12))
    fig.suptitle('musl Optimization Benchmark: Original vs Optimized', fontsize=16, fontweight='bold')
    
    # Plot 1: memcmp comparison
    ax1 = axes[0, 0]
    if 'memcmp' in original_results and 'memcmp' in optimized_results:
        orig_sizes = sorted(original_results['memcmp'].keys())
        orig_means = [original_results['memcmp'][s]['mean'] for s in orig_sizes]
        opt_sizes = sorted(optimized_results['memcmp'].keys())
        opt_means = [optimized_results['memcmp'][s]['mean'] for s in opt_sizes]
        
        ax1.plot(orig_sizes, orig_means, 'o-', label='Original', linewidth=2, markersize=8)
        ax1.plot(opt_sizes, opt_means, 's-', label='Optimized (SIMD)', linewidth=2, markersize=8)
        ax1.set_xlabel('Buffer Size (bytes)', fontsize=11)
        ax1.set_ylabel('Time (seconds)', fontsize=11)
        ax1.set_title('memcmp Performance', fontsize=12, fontweight='bold')
        ax1.legend()
        ax1.grid(True, alpha=0.3)
        ax1.set_xscale('log', base=2)
        ax1.set_yscale('log')
    
    # Plot 2: strcmp comparison
    ax2 = axes[0, 1]
    if 'strcmp' in original_results and 'strcmp' in optimized_results:
        orig_sizes = sorted(original_results['strcmp'].keys())
        orig_means = [original_results['strcmp'][s]['mean'] for s in orig_sizes]
        opt_sizes = sorted(optimized_results['strcmp'].keys())
        opt_means = [optimized_results['strcmp'][s]['mean'] for s in opt_sizes]
        
        ax2.plot(orig_sizes, orig_means, 'o-', label='Original', linewidth=2, markersize=8)
        ax2.plot(opt_sizes, opt_means, 's-', label='Optimized (SIMD)', linewidth=2, markersize=8)
        ax2.set_xlabel('String Length (bytes)', fontsize=11)
        ax2.set_ylabel('Time (seconds)', fontsize=11)
        ax2.set_title('strcmp Performance', fontsize=12, fontweight='bold')
        ax2.legend()
        ax2.grid(True, alpha=0.3)
        ax2.set_xscale('log', base=2)
        ax2.set_yscale('log')
    
    # Plot 3: Speedup comparison
    ax3 = axes[1, 0]
    speedup_data = {}
    for test_name in ['memcmp', 'strcmp']:
        if test_name in original_results and test_name in optimized_results:
            orig_data = original_results[test_name]
            opt_data = optimized_results[test_name]
            common_sizes = sorted(set(orig_data.keys()) & set(opt_data.keys()))
            
            speedups = []
            sizes = []
            for size in common_sizes:
                orig_mean = orig_data[size]['mean']
                opt_mean = opt_data[size]['mean']
                if opt_mean > 0:
                    speedup = orig_mean / opt_mean
                    speedups.append(speedup)
                    sizes.append(size)
            
            if speedups:
                speedup_data[test_name] = (sizes, speedups)
                ax3.plot(sizes, speedups, 'o-', label=f'{test_name} speedup', linewidth=2, markersize=8)
    
    ax3.axhline(y=1.0, color='r', linestyle='--', alpha=0.5, label='No speedup')
    ax3.set_xlabel('Size (bytes)', fontsize=11)
    ax3.set_ylabel('Speedup (x times faster)', fontsize=11)
    ax3.set_title('Optimization Speedup', fontsize=12, fontweight='bold')
    ax3.legend()
    ax3.grid(True, alpha=0.3)
    ax3.set_xscale('log', base=2)
    
    # Plot 4: Summary statistics table
    ax4 = axes[1, 1]
    ax4.axis('off')
    
    # Calculate summary statistics
    table_data = [['Test', 'Avg Speedup', 'Max Speedup', 'Min Speedup']]
    
    for test_name in ['memcmp', 'strcmp']:
        if test_name in original_results and test_name in optimized_results:
            orig_data = original_results[test_name]
            opt_data = optimized_results[test_name]
            common_sizes = sorted(set(orig_data.keys()) & set(opt_data.keys()))
            
            speedups = []
            for size in common_sizes:
                orig_mean = orig_data[size]['mean']
                opt_mean = opt_data[size]['mean']
                if opt_mean > 0:
                    speedups.append(orig_mean / opt_mean)
            
            if speedups:
                avg_speedup = statistics.mean(speedups)
                max_speedup = max(speedups)
                min_speedup = min(speedups)
                table_data.append([
                    test_name,
                    f'{avg_speedup:.2f}x',
                    f'{max_speedup:.2f}x',
                    f'{min_speedup:.2f}x'
                ])
    
    if len(table_data) > 1:
        table = ax4.table(cellText=table_data[1:], colLabels=table_data[0],
                         cellLoc='center', loc='center')
        table.auto_set_font_size(False)
        table.set_fontsize(10)
        table.scale(1, 2)
        
        # Style header row
        for i in range(len(table_data[0])):
            table[(0, i)].set_facecolor('#40466e')
            table[(0, i)].set_text_props(weight='bold', color='white')
    
    ax4.set_title('Summary Statistics', fontsize=12, fontweight='bold', pad=20)
    
    plt.tight_layout()
    plt.savefig(output_file, dpi=150, bbox_inches='tight')
    print(f"\n✓ Results saved to {output_file}")
    
    return fig

def main():
    # Configuration
    musl_source = os.path.abspath('musl')
    original_prefix = '/tmp/musl-original'
    optimized_prefix = '/tmp/musl-optimized'
    
    if not os.path.exists(musl_source):
        print(f"Error: musl source directory not found at {musl_source}")
        print("Please run this script from the directory containing the musl folder")
        sys.exit(1)
    
    # Check if we should skip building (for testing)
    skip_build = '--skip-build' in sys.argv
    
    if not skip_build:
        # Backup optimized files
        print("Step 1: Backing up optimized files...")
        backed_up = backup_optimized_files(musl_source)
        
        # Build original musl (without optimizations)
        print("\nStep 2: Building original musl (without optimizations)...")
        disabled = disable_optimizations(musl_source)
        if not build_musl(musl_source, original_prefix, "original", use_optimizations=False):
            enable_optimizations(disabled)
            print("Failed to build original musl")
            sys.exit(1)
        enable_optimizations(disabled)
        
        # Build optimized musl (with optimizations)
        print("\nStep 3: Building optimized musl (with SIMD optimizations)...")
        if not build_musl(musl_source, optimized_prefix, "optimized", use_optimizations=True):
            print("Failed to build optimized musl")
            sys.exit(1)
    else:
        print("Skipping build (using --skip-build flag)")
        if not os.path.exists(original_prefix) or not os.path.exists(optimized_prefix):
            print("Error: Install directories don't exist. Remove --skip-build to build.")
            sys.exit(1)
    
    # Run benchmarks
    step_num = 4 if not skip_build else 1
    print(f"\nStep {step_num}: Running benchmarks...")
    original_results = run_benchmarks(original_prefix, "original", TEST_CASES)
    optimized_results = run_benchmarks(optimized_prefix, "optimized", TEST_CASES)
    
    # Create visualization
    print(f"\nStep {step_num + 1}: Creating visualization...")
    plot_comparison(original_results, optimized_results)
    
    # Print summary
    print("\n" + "="*60)
    print("BENCHMARK SUMMARY")
    print("="*60)
    
    for test_name in ['memcmp', 'strcmp']:
        if test_name in original_results and test_name in optimized_results:
            orig_data = original_results[test_name]
            opt_data = optimized_results[test_name]
            common_sizes = sorted(set(orig_data.keys()) & set(opt_data.keys()))
            
            print(f"\n{test_name.upper()}:")
            print(f"{'Size':<10} {'Original':<12} {'Optimized':<12} {'Speedup':<10}")
            print("-" * 50)
            
            for size in common_sizes:
                orig_mean = orig_data[size]['mean']
                opt_mean = opt_data[size]['mean']
                speedup = orig_mean / opt_mean if opt_mean > 0 else 0
                print(f"{size:<10} {orig_mean:<12.6f} {opt_mean:<12.6f} {speedup:.2f}x")
    
    print("\n" + "="*60)

if __name__ == '__main__':
    main()

