#!/usr/bin/env python3
"""
Script to count the number of different SIMD registers used in executables.
Uses objdump to disassemble the binary and parses the assembly output.
"""

import subprocess
import re
import sys
import argparse
import json
import hashlib
import os
from collections import defaultdict


def compute_md5(file_path):
    """Compute MD5 checksum of a file."""
    hash_md5 = hashlib.md5()
    try:
        with open(file_path, "rb") as f:
            for chunk in iter(lambda: f.read(4096), b""):
                hash_md5.update(chunk)
        return hash_md5.hexdigest()
    except (IOError, OSError):
        return None


def load_cache(cache_file):
    """Load cache from JSON file.
    
    Cache structure: {md5sum: {"registers": [list of register names], "count": count}}
    """
    if not os.path.exists(cache_file):
        return {}
    try:
        with open(cache_file, 'r') as f:
            cache = json.load(f)
        # Convert register lists back to sets for easier use
        for md5sum in cache:
            if 'registers' in cache[md5sum]:
                cache[md5sum]['registers'] = set(cache[md5sum]['registers'])
        return cache
    except (json.JSONDecodeError, IOError, OSError):
        return {}


def save_cache(cache_file, cache):
    """Save cache to JSON file.
    
    Cache structure: {md5sum: {"registers": [list of register names], "count": count}}
    Only stores the register names and count, not assembly.
    """
    # Convert sets to lists for JSON serialization
    cache_copy = {}
    for md5sum, data in cache.items():
        cache_copy[md5sum] = {}
        if 'registers' in data:
            cache_copy[md5sum]['registers'] = list(data['registers'])
        if 'count' in data:
            cache_copy[md5sum]['count'] = data['count']
    
    try:
        with open(cache_file, 'w') as f:
            json.dump(cache_copy, f, indent=2)
    except (IOError, OSError) as e:
        print(f"Warning: Could not save cache to {cache_file}: {e}", file=sys.stderr)


def get_shared_libraries(executable_path):
    """Get list of shared libraries loaded by an executable using ldd."""
    try:
        result = subprocess.run(
            ['ldd', executable_path],
            capture_output=True,
            text=True,
            check=True
        )
        libraries = []
        for line in result.stdout.split('\n'):
            line = line.strip()
            if not line or '=>' not in line:
                continue
            # Parse lines like: "libc.so.6 => /lib/x86_64-linux-gnu/libc.so.6 (0x...)"
            # or: "/lib64/ld-linux-x86-64.so.2 (0x...)"
            if '=>' in line:
                parts = line.split('=>')
                if len(parts) == 2:
                    lib_path = parts[1].strip().split()[0]  # Get path before address
                    if lib_path and lib_path != 'not':
                        libraries.append(lib_path)
            elif line.startswith('/'):
                # Direct path (like ld-linux)
                lib_path = line.split()[0]
                if lib_path:
                    libraries.append(lib_path)
        return libraries
    except subprocess.CalledProcessError:
        # ldd might fail for statically linked binaries or non-ELF files
        return []
    except FileNotFoundError:
        # ldd not found, return empty list
        return []


def get_assembly(objdump_path, binary_path):
    """Run objdump to get assembly code from a binary (executable or library)."""
    try:
        result = subprocess.run(
            [objdump_path, '-d', binary_path],
            capture_output=True,
            text=True,
            check=True
        )
        return result.stdout
    except subprocess.CalledProcessError:
        # Some libraries might not be disassemblable, return empty
        return ""
    except FileNotFoundError:
        print(f"Error: objdump not found. Please install binutils.", file=sys.stderr)
        sys.exit(1)


def extract_simd_registers_from_line(line):
    """Extract SIMD register names from a single line of assembly."""
    # Patterns for different SIMD register types:
    # xmm0-xmm15 (SSE), ymm0-ymm15 (AVX), zmm0-zmm31 (AVX-512), mm0-mm7 (MMX)
    # Also handle %xmm0, xmm0, %ymm0, etc. (with or without % prefix)
    
    simd_patterns = [
        r'%?([xyz]mm\d+)',  # xmm, ymm, zmm registers
        r'%?(mm\d+)',       # MMX registers
    ]
    
    registers = set()
    
    for pattern in simd_patterns:
        matches = re.finditer(pattern, line, re.IGNORECASE)
        for match in matches:
            reg = match.group(1).lower()
            registers.add(reg)
    
    return registers


def extract_simd_registers(assembly):
    """Extract all SIMD register names from assembly code."""
    registers = set()
    for line in assembly.split('\n'):
        registers.update(extract_simd_registers_from_line(line))
    return registers


def is_executable_file(file_path):
    """Check if a path is an executable file (not a symlink)."""
    if not os.path.exists(file_path):
        return False
    if os.path.islink(file_path):
        return False  # Exclude symlinks
    if not os.path.isfile(file_path):
        return False
    return os.access(file_path, os.X_OK)


def find_executables_in_directory(directory_path):
    """Recursively find all executable files in a directory and its subdirectories.
    
    Returns a list of executable file paths (excluding symlinks).
    """
    executables = []
    try:
        for root, dirs, files in os.walk(directory_path):
            for file in files:
                file_path = os.path.join(root, file)
                if is_executable_file(file_path):
                    executables.append(file_path)
    except (OSError, PermissionError) as e:
        print(f"Warning: Error scanning directory {directory_path}: {e}", file=sys.stderr)
    return executables


def expand_paths(paths):
    """Expand paths: if a path is a directory, find all executables in it recursively.
    If it's an executable file, add it to the list.
    
    Returns a list of executable file paths.
    """
    expanded = []
    for path in paths:
        if not os.path.exists(path):
            print(f"Warning: Path does not exist: {path}", file=sys.stderr)
            continue
        
        if os.path.isdir(path):
            # It's a directory, find all executables recursively
            executables = find_executables_in_directory(path)
            expanded.extend(executables)
        elif is_executable_file(path):
            # It's an executable file
            expanded.append(path)
        else:
            print(f"Warning: Path is not an executable file or directory: {path}", file=sys.stderr)
    
    return expanded


def parse_functions_with_simd(assembly):
    """Parse assembly to find functions and their SIMD register usage.
    
    Returns a dictionary mapping function names to sets of SIMD registers.
    """
    # Pattern to match function names in objdump output:
    # Examples: "0000000000000000 <function_name>:", "0000000000000000 <function_name@plt>:"
    function_pattern = re.compile(r'^[0-9a-fA-F]+\s+<([^>@]+)(?:@[^>]+)?>:')
    
    functions = {}  # function_name -> set of SIMD registers
    current_function = None
    current_registers = set()
    
    for line in assembly.split('\n'):
        # Check if this line starts a new function
        func_match = function_pattern.match(line)
        if func_match:
            # Save previous function if it had SIMD registers
            if current_function and current_registers:
                functions[current_function] = current_registers.copy()
            
            # Start new function
            current_function = func_match.group(1)
            current_registers = set()
        else:
            # Check for SIMD registers in this line
            if current_function:
                line_registers = extract_simd_registers_from_line(line)
                current_registers.update(line_registers)
    
    # Don't forget the last function
    if current_function and current_registers:
        functions[current_function] = current_registers
    
    return functions


def count_simd_registers(executable_path, objdump_path='objdump'):
    """Count the number of different SIMD registers used in an executable."""
    assembly = get_assembly(objdump_path, executable_path)
    registers = extract_simd_registers(assembly)
    return len(registers), registers


def main():
    parser = argparse.ArgumentParser(
        description='Count SIMD registers used in executable(s)',
        formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument(
        'paths',
        nargs='+',
        help='Path(s) to executable file(s) or directory/directories containing executables'
    )
    parser.add_argument(
        '--objdump',
        default='objdump',
        help='Path to objdump binary (default: objdump)'
    )
    parser.add_argument(
        '--cache-file',
        default='.simd_register_cache.json',
        help='Path to cache file (default: .simd_register_cache.json)'
    )
    
    args = parser.parse_args()
    
    # Expand paths: convert directories to lists of executable files
    executables = expand_paths(args.paths)
    
    if not executables:
        print("Error: No executable files found in the provided paths.", file=sys.stderr)
        sys.exit(1)
    
    # Load cache
    cache = load_cache(args.cache_file)
    cache_updated = False
    
    results = {}
    binary_info = {}  # exe_path -> list of (binary_path, binary_name) tuples
    
    for exe_path in executables:
        try:
            # Only analyze the executable itself (shared libraries disabled)
            binaries_to_analyze = [(exe_path, exe_path.split('/')[-1])]
            
            binary_info[exe_path] = binaries_to_analyze
            
            # Process all binaries (executable + shared libraries)
            all_registers = set()
            
            for binary_path, binary_name in binaries_to_analyze:
                # Compute MD5 for cache key
                md5sum = compute_md5(binary_path)
                if not md5sum:
                    # If we can't compute MD5, skip caching for this file
                    print(f"Warning: Could not compute MD5 for {binary_path}, skipping cache", file=sys.stderr)
                    md5sum = None
                
                # Check if we have cached registers
                if md5sum is not None and md5sum in cache and 'registers' in cache[md5sum]:
                    # Use cached registers - skip objdump!
                    binary_registers = cache[md5sum]['registers']
                else:
                    # Not in cache, need to run objdump and extract registers
                    assembly = get_assembly(args.objdump, binary_path)
                    if not assembly:
                        continue
                    
                    # Extract registers
                    binary_registers = extract_simd_registers(assembly)
                    
                    # Save to cache
                    if md5sum is not None:
                        if md5sum not in cache:
                            cache[md5sum] = {}
                        cache[md5sum]['registers'] = binary_registers.copy()
                        cache[md5sum]['count'] = len(binary_registers)
                        cache_updated = True
                
                # Add to combined set
                all_registers.update(binary_registers)
            
            results[exe_path] = len(all_registers)
            print(exe_path + ': ' + str(len(all_registers)))
        except Exception as e:
            print(f"Error processing {exe_path}: {e}", file=sys.stderr)
            continue
    
    if not results:
        print("No executables were successfully processed.", file=sys.stderr)
        sys.exit(1)
    
    # Save cache if it was updated
    if cache_updated:
        save_cache(args.cache_file, cache)
    
    # Print results for each executable
    for exe_path in executables:
        if exe_path not in results:
            continue
        
        print(f"\n{exe_path}:")
        print(f"Total: {results[exe_path]} different SIMD registers in executable")
        
        # Show which binaries were analyzed
        if exe_path in binary_info:
            binaries = binary_info[exe_path]
            print(f"Analyzed {len(binaries)} binary/binarie{'s' if len(binaries) != 1 else ''}: {', '.join(name for _, name in binaries)}")
    
    # If single executable, we've already printed details above
    if len(results) == 1:
        pass  # Details already printed above
    else:
        # Multiple executables: use matplotlib to visualize
        try:
            import matplotlib.pyplot as plt
        except ImportError:
            print("Error: matplotlib is required for visualizing multiple executables.", file=sys.stderr)
            print("Install it with: pip install matplotlib", file=sys.stderr)
            sys.exit(1)
        
        # Prepare data for plotting
        exe_names = [exe_path.split('/')[-1] for exe_path in results.keys()]
        counts = list(results.values())
        
        # Create bar chart
        plt.figure(figsize=(max(8, len(exe_names) * 0.8), 6))
        bars = plt.bar(range(len(exe_names)), counts, color='steelblue', edgecolor='black')
        
        # Add value labels on bars
        for i, (bar, count) in enumerate(zip(bars, counts)):
            plt.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 0.1,
                    str(count), ha='center', va='bottom', fontweight='bold')
        
        plt.xlabel('Executable', fontsize=12)
        plt.ylabel('Number of Different SIMD Registers', fontsize=12)
        plt.title('SIMD Register Usage Across Executables', fontsize=14, fontweight='bold')
        plt.xticks(range(len(exe_names)), exe_names, rotation=45, ha='right')
        plt.grid(axis='y', alpha=0.3, linestyle='--')
        plt.tight_layout()
        
        # Show the plot
        plt.show()


if __name__ == '__main__':
    main()

