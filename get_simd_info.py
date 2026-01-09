#!/usr/bin/env python3
"""
Script to count the number of different SIMD registers used in executables, shared libraries, and assembly files.
For executables and shared libraries: uses objdump to disassemble the binary and parses the assembly output.
For assembly files: reads and parses the assembly source directly.
Shows SIMD register usage per function for assembly files.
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


def is_shared_library(file_path):
    """Check if a path is a shared library file (not a symlink)."""
    if not os.path.exists(file_path):
        return False
    if os.path.islink(file_path):
        return False  # Exclude symlinks
    if not os.path.isfile(file_path):
        return False
    # Check common shared library extensions
    shared_lib_extensions = {'.so', '.SO'}
    _, ext = os.path.splitext(file_path)
    # Also check for .so.X or .so.X.Y patterns
    if ext in shared_lib_extensions:
        return True
    # Check if filename contains .so followed by numbers
    basename = os.path.basename(file_path)
    if '.so.' in basename:
        return True
    return False


def is_assembly_file(file_path):
    """Check if a path is an assembly source file."""
    if not os.path.exists(file_path):
        return False
    if os.path.islink(file_path):
        return False  # Exclude symlinks
    if not os.path.isfile(file_path):
        return False
    # Check common assembly file extensions
    assembly_extensions = {'.s', '.S', '.asm', '.ASM'}
    _, ext = os.path.splitext(file_path)
    return ext in assembly_extensions


def find_executables_in_directory(directory_path):
    """Recursively find all executable files and shared libraries in a directory and its subdirectories.
    
    Returns a list of executable file and shared library paths (excluding symlinks).
    """
    executables = []
    try:
        for root, dirs, files in os.walk(directory_path):
            for file in files:
                file_path = os.path.join(root, file)
                if is_executable_file(file_path) or is_shared_library(file_path):
                    executables.append(file_path)
    except (OSError, PermissionError) as e:
        print(f"Warning: Error scanning directory {directory_path}: {e}", file=sys.stderr)
    return executables


def find_assembly_files_in_directory(directory_path):
    """Recursively find all assembly files in a directory and its subdirectories.
    
    Returns a list of assembly file paths (excluding symlinks).
    """
    assembly_files = []
    try:
        for root, dirs, files in os.walk(directory_path):
            for file in files:
                file_path = os.path.join(root, file)
                if is_assembly_file(file_path):
                    assembly_files.append(file_path)
    except (OSError, PermissionError) as e:
        print(f"Warning: Error scanning directory {directory_path}: {e}", file=sys.stderr)
    return assembly_files


def expand_paths(paths):
    """Expand paths: if a path is a directory, find all executables, shared libraries, and assembly files recursively.
    If it's an executable file, shared library, or assembly file, add it to the list.
    
    Returns a list of tuples: (file_path, file_type) where file_type is 'executable' or 'assembly'.
    Shared libraries are treated as 'executable'.
    """
    expanded = []
    for path in paths:
        if not os.path.exists(path):
            print(f"Warning: Path does not exist: {path}", file=sys.stderr)
            continue
        
        if os.path.isdir(path):
            # It's a directory, find all executables, shared libraries, and assembly files recursively
            executables = find_executables_in_directory(path)
            assembly_files = find_assembly_files_in_directory(path)
            expanded.extend([(exe, 'executable') for exe in executables])
            expanded.extend([(asm, 'assembly') for asm in assembly_files])
        elif is_executable_file(path) or is_shared_library(path):
            # It's an executable file or shared library (treat shared libraries as executables)
            expanded.append((path, 'executable'))
        elif is_assembly_file(path):
            # It's an assembly file
            expanded.append((path, 'assembly'))
        else:
            print(f"Warning: Path is not an executable file, shared library, assembly file, or directory: {path}", file=sys.stderr)
    
    return expanded


def parse_functions_with_simd_from_objdump(assembly):
    """Parse objdump assembly output to find functions, their SIMD register usage, and callstacks.
    
    Returns a tuple: (functions_dict, callstacks_dict, functions_without_simd)
    functions_dict: function_name -> set of SIMD registers
    callstacks_dict: function_name -> set of called function names
    functions_without_simd: list of function names that don't use SIMD registers
    """
    # Pattern to match function names in objdump output:
    # Examples: "0000000000000000 <function_name>:", "0000000000000000 <function_name@plt>:"
    function_pattern = re.compile(r'^[0-9a-fA-F]+\s+<([^>@]+)(?:@[^>]+)?>:')
    # Pattern to match call instructions: "call   400520 <function_name>" or "callq  400520 <function_name>"
    call_pattern = re.compile(r'\s+callq?\s+[0-9a-fA-F]+\s+<([^>@]+)(?:@[^>]+)?>')
    
    functions = {}  # function_name -> set of SIMD registers
    callstacks = {}  # function_name -> set of called function names
    all_functions = set()  # Track all functions we've seen
    current_function = None
    current_registers = set()
    current_calls = set()
    
    for line in assembly.split('\n'):
        # Check if this line starts a new function
        func_match = function_pattern.match(line)
        if func_match:
            # Save previous function if it had SIMD registers or calls
            if current_function:
                all_functions.add(current_function)
                if current_registers:
                    functions[current_function] = current_registers.copy()
                if current_calls:
                    callstacks[current_function] = current_calls.copy()
            
            # Start new function
            current_function = func_match.group(1)
            current_registers = set()
            current_calls = set()
        else:
            # Check for SIMD registers in this line
            if current_function:
                line_registers = extract_simd_registers_from_line(line)
                current_registers.update(line_registers)
                
                # Check for call instructions
                call_match = call_pattern.search(line)
                if call_match:
                    called_func = call_match.group(1)
                    current_calls.add(called_func)
    
    # Don't forget the last function
    if current_function:
        all_functions.add(current_function)
        if current_registers:
            functions[current_function] = current_registers
        if current_calls:
            callstacks[current_function] = current_calls
    
    # Find functions without SIMD registers
    functions_without_simd = sorted(all_functions - set(functions.keys()))
    
    return functions, callstacks, functions_without_simd


def parse_functions_with_simd_from_assembly_file(assembly_content):
    """Parse assembly source file to find functions, their SIMD register usage, and callstacks.
    
    Assembly files typically have functions marked with labels like:
        function_name:
            mov xmm0, ...
            call other_function
    
    Returns a tuple: (functions_dict, callstacks_dict, functions_without_simd)
    functions_dict: function_name -> set of SIMD registers
    callstacks_dict: function_name -> set of called function names
    functions_without_simd: list of function names that don't use SIMD registers
    """
    # Pattern to match function labels in assembly files:
    # Examples: "function_name:", ".Lfunction_name:", "_function_name:"
    # Also handle directives like .type, .globl that might precede the label
    function_pattern = re.compile(r'^([a-zA-Z_][a-zA-Z0-9_.]*)\s*:')
    # Pattern to match call instructions: "call function_name" or "callq function_name"
    call_pattern = re.compile(r'\s+callq?\s+([a-zA-Z_][a-zA-Z0-9_.]*)')
    
    functions = {}  # function_name -> set of SIMD registers
    callstacks = {}  # function_name -> set of called function names
    all_functions = set()  # Track all functions we've seen
    current_function = None
    current_registers = set()
    current_calls = set()
    
    for line in assembly_content.split('\n'):
        # Remove comments
        original_line = line
        line = re.sub(r'#.*$', '', line)  # Remove # comments
        line = re.sub(r'//.*$', '', line)  # Remove // comments
        line = line.strip()
        
        if not line:
            continue
        
        # Check if this line starts a new function (label)
        func_match = function_pattern.match(line)
        if func_match:
            # Save previous function if it had SIMD registers or calls
            if current_function:
                all_functions.add(current_function)
                if current_registers:
                    functions[current_function] = current_registers.copy()
                if current_calls:
                    callstacks[current_function] = current_calls.copy()
            
            # Start new function
            func_name = func_match.group(1)
            # Skip local labels (starting with .L) unless they're the only function
            if not func_name.startswith('.L') or current_function is None:
                current_function = func_name
                current_registers = set()
                current_calls = set()
        else:
            # Check for SIMD registers in this line
            if current_function:
                line_registers = extract_simd_registers_from_line(line)
                current_registers.update(line_registers)
                
                # Check for call instructions
                call_match = call_pattern.search(line)
                if call_match:
                    called_func = call_match.group(1)
                    current_calls.add(called_func)
    
    # Don't forget the last function
    if current_function:
        all_functions.add(current_function)
        if current_registers:
            functions[current_function] = current_registers
        if current_calls:
            callstacks[current_function] = current_calls
    
    # Find functions without SIMD registers
    functions_without_simd = sorted(all_functions - set(functions.keys()))
    
    return functions, callstacks, functions_without_simd


def read_assembly_file(file_path):
    """Read an assembly source file."""
    try:
        with open(file_path, 'r', encoding='utf-8', errors='ignore') as f:
            return f.read()
    except (IOError, OSError) as e:
        print(f"Error reading assembly file {file_path}: {e}", file=sys.stderr)
        return ""


def count_simd_registers(executable_path, objdump_path='objdump'):
    """Count the number of different SIMD registers used in an executable."""
    assembly = get_assembly(objdump_path, executable_path)
    registers = extract_simd_registers(assembly)
    return len(registers), registers


def main():
    parser = argparse.ArgumentParser(
        description='Count SIMD registers used in executable(s), shared library/libraries, and assembly file(s)',
        formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument(
        'paths',
        nargs='+',
        help='Path(s) to executable file(s), shared library/libraries (.so), assembly file(s), or directory/directories containing them'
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
    
    # Expand paths: convert directories to lists of executable and assembly files
    files_to_process = expand_paths(args.paths)
    
    if not files_to_process:
        print("Error: No executable or assembly files found in the provided paths.", file=sys.stderr)
        sys.exit(1)
    
    # Load cache
    cache = load_cache(args.cache_file)
    cache_updated = False
    
    results = {}  # file_path -> count
    file_info = {}  # file_path -> {'type': 'executable'|'assembly', 'functions': {...}}
    
    for file_path, file_type in files_to_process:
        try:
            # Compute MD5 for cache key
            md5sum = compute_md5(file_path)
            if not md5sum:
                print(f"Warning: Could not compute MD5 for {file_path}, skipping cache", file=sys.stderr)
                md5sum = None
            
            all_registers = set()
            functions = {}
            callstacks = {}
            functions_without_simd = []
            
            # Check if we have cached registers
            if md5sum is not None and md5sum in cache and 'registers' in cache[md5sum]:
                # Use cached registers
                all_registers = cache[md5sum]['registers'].copy()
                # Still need to parse functions and callstacks for display (not cached)
                if file_type == 'executable':
                    assembly = get_assembly(args.objdump, file_path)
                    if assembly:
                        functions, callstacks, functions_without_simd = parse_functions_with_simd_from_objdump(assembly)
                else:  # assembly file
                    assembly_content = read_assembly_file(file_path)
                    if assembly_content:
                        functions, callstacks, functions_without_simd = parse_functions_with_simd_from_assembly_file(assembly_content)
            else:
                # Not in cache, need to process
                if file_type == 'executable':
                    # Process executable with objdump
                    assembly = get_assembly(args.objdump, file_path)
                    if not assembly:
                        continue
                    
                    # Extract registers
                    all_registers = extract_simd_registers(assembly)
                    # Parse functions and callstacks for display
                    functions, callstacks, functions_without_simd = parse_functions_with_simd_from_objdump(assembly)
                else:  # assembly file
                    # Read and parse assembly file directly
                    assembly_content = read_assembly_file(file_path)
                    if not assembly_content:
                        continue
                    
                    # Extract registers
                    all_registers = extract_simd_registers(assembly_content)
                    # Parse functions and callstacks for display
                    functions, callstacks, functions_without_simd = parse_functions_with_simd_from_assembly_file(assembly_content)
                
                # Save to cache
                if md5sum is not None:
                    if md5sum not in cache:
                        cache[md5sum] = {}
                    cache[md5sum]['registers'] = all_registers.copy()
                    cache[md5sum]['count'] = len(all_registers)
                    cache_updated = True
            
            results[file_path] = len(all_registers)
            file_info[file_path] = {
                'type': file_type,
                'functions': functions,
                'callstacks': callstacks,
                'functions_without_simd': functions_without_simd
            }
            print(f"{file_path} ({file_type}): {len(all_registers)}")
        except Exception as e:
            print(f"Error processing {file_path}: {e}", file=sys.stderr)
            continue
    
    if not results:
        print("No executables were successfully processed.", file=sys.stderr)
        sys.exit(1)
    
    # Save cache if it was updated
    if cache_updated:
        save_cache(args.cache_file, cache)
    
    # Print results for each file
    for file_path, file_type in files_to_process:
        if file_path not in results:
            continue
        
        file_type_label = "executable" if file_type == 'executable' else "assembly file"
        print(f"\n{file_path} ({file_type_label}):")
        print(f"Total: {results[file_path]} different SIMD registers")
        
        # Show function details for both executables and assembly files
        if file_path in file_info and file_info[file_path]['functions']:
            functions = file_info[file_path]['functions']
            callstacks = file_info[file_path].get('callstacks', {})
            print("\nFunctions using SIMD registers:")
            print("-" * 80)
            
            def sort_key(reg):
                """Sort registers by type (xmm, ymm, zmm, mm) then by number."""
                reg_lower = reg.lower()
                if reg_lower.startswith('xmm'):
                    type_order = 0
                    num_match = re.search(r'\d+', reg_lower)
                    num = int(num_match.group()) if num_match else 999
                elif reg_lower.startswith('ymm'):
                    type_order = 1
                    num_match = re.search(r'\d+', reg_lower)
                    num = int(num_match.group()) if num_match else 999
                elif reg_lower.startswith('zmm'):
                    type_order = 2
                    num_match = re.search(r'\d+', reg_lower)
                    num = int(num_match.group()) if num_match else 999
                elif reg_lower.startswith('mm'):
                    type_order = 3
                    num_match = re.search(r'\d+', reg_lower)
                    num = int(num_match.group()) if num_match else 999
                else:
                    type_order = 4
                    num = 999
                return (type_order, num)
            
            for func_name in sorted(functions.keys()):
                registers = sorted(functions[func_name], key=sort_key)
                regs_str = ', '.join(registers)
                print(f"  {func_name}: {regs_str} ({len(registers)} register{'s' if len(registers) != 1 else ''})")
                
                # Show callstack (functions called by this function)
                if func_name in callstacks and callstacks[func_name]:
                    called_funcs = sorted(callstacks[func_name])
                    calls_str = ', '.join(called_funcs)
                    print(f"    -> calls: {calls_str}")
    
    # Collect called functions and their SIMD registers for summary output
    called_func_registers_summary = {}  # called_function_name -> set of SIMD registers
    function_call_count_summary = {}  # function_name -> count
    
    for file_path in results.keys():
        if file_path in file_info and 'callstacks' in file_info[file_path]:
            callstacks = file_info[file_path]['callstacks']
            functions = file_info[file_path]['functions']
            
            # For each function in this file
            for func_name, called_funcs in callstacks.items():
                # Get SIMD registers used by this calling function
                func_registers = functions.get(func_name, set())
                
                # For each function it calls, add the SIMD registers
                for called_func in called_funcs:
                    if called_func not in called_func_registers_summary:
                        called_func_registers_summary[called_func] = set()
                    called_func_registers_summary[called_func].update(func_registers)
            
            # Count how many files call each function
            file_calls = set()
            for func_name, called_funcs in callstacks.items():
                file_calls.update(called_funcs)
            for called_func in file_calls:
                function_call_count_summary[called_func] = function_call_count_summary.get(called_func, 0) + 1
    
    # Print called functions with their SIMD registers
    if called_func_registers_summary:
        print("\n" + "=" * 80)
        print("Called Functions and Their SIMD Registers:")
        print("=" * 80)
        
        def sort_key(reg):
            """Sort registers by type (xmm, ymm, zmm, mm) then by number."""
            reg_lower = reg.lower()
            if reg_lower.startswith('xmm'):
                type_order = 0
                num_match = re.search(r'\d+', reg_lower)
                num = int(num_match.group()) if num_match else 999
            elif reg_lower.startswith('ymm'):
                type_order = 1
                num_match = re.search(r'\d+', reg_lower)
                num = int(num_match.group()) if num_match else 999
            elif reg_lower.startswith('zmm'):
                type_order = 2
                num_match = re.search(r'\d+', reg_lower)
                num = int(num_match.group()) if num_match else 999
            elif reg_lower.startswith('mm'):
                type_order = 3
                num_match = re.search(r'\d+', reg_lower)
                num = int(num_match.group()) if num_match else 999
            else:
                type_order = 4
                num = 999
            return (type_order, num)
        
        # Sort by frequency first, then alphabetically
        sorted_called_funcs = sorted(called_func_registers_summary.items(), 
                                    key=lambda x: (-function_call_count_summary.get(x[0], 0), x[0]))
        
        for called_func, registers in sorted_called_funcs:
            if registers:
                sorted_regs = sorted(registers, key=sort_key)
                regs_str = ', '.join(sorted_regs)
                count = function_call_count_summary.get(called_func, 0)
                print(f"  {called_func}: {regs_str} ({len(registers)} register{'s' if len(registers) != 1 else ''}) [called by {count} file{'s' if count != 1 else ''}]")
            else:
                count = function_call_count_summary.get(called_func, 0)
                print(f"  {called_func}: (no SIMD registers) [called by {count} file{'s' if count != 1 else ''}]")
    
    # If single file, we've already printed details above
    if len(results) == 1:
        pass  # Details already printed above
    else:
        # Multiple files: use matplotlib to visualize
        try:
            import matplotlib
            # Try to use a non-interactive backend if display is not available
            try:
                import matplotlib.pyplot as plt
            except Exception:
                # Fallback to non-interactive backend
                matplotlib.use('Agg')
                import matplotlib.pyplot as plt
        except ImportError:
            print("Error: matplotlib is required for visualizing multiple files.", file=sys.stderr)
            print("Install it with: pip install matplotlib", file=sys.stderr)
            sys.exit(1)
        
        # Prepare data for plotting
        file_names = []
        counts = []
        colors = []
        for file_path in results.keys():
            file_names.append(file_path.split('/')[-1])
            counts.append(results[file_path])
            # Color code by file type
            if file_path in file_info:
                colors.append('steelblue' if file_info[file_path]['type'] == 'executable' else 'coral')
            else:
                colors.append('steelblue')
        
        # Limit figure size for very large datasets
        max_width = 50
        if len(file_names) > max_width:
            print(f"Warning: Too many files ({len(file_names)}) to display. Showing first {max_width}.", file=sys.stderr)
            file_names = file_names[:max_width]
            counts = counts[:max_width]
            colors = colors[:max_width]
        
        try:
            # Use the already collected data
            function_call_count = function_call_count_summary
            called_func_registers = called_func_registers_summary
            
            # Create figure with two subplots
            fig_width = min(max(8, len(file_names) * 0.8), 50)  # Cap at 50 inches
            fig = plt.figure(figsize=(fig_width, 12))
            
            # First subplot: Bar chart
            ax1 = plt.subplot(2, 1, 1)
            bars = ax1.bar(range(len(file_names)), counts, color=colors, edgecolor='black')
            
            # Add value labels on bars
            for i, (bar, count) in enumerate(zip(bars, counts)):
                ax1.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 0.1,
                        str(count), ha='center', va='bottom', fontweight='bold')
            
            ax1.set_xlabel('File', fontsize=12)
            ax1.set_ylabel('Number of Different SIMD Registers', fontsize=12)
            ax1.set_title('SIMD Register Usage Across Files', fontsize=14, fontweight='bold')
            ax1.set_xticks(range(len(file_names)))
            ax1.set_xticklabels(file_names, rotation=45, ha='right')
            ax1.grid(axis='y', alpha=0.3, linestyle='--')
            
            # Add legend for file types
            from matplotlib.patches import Patch
            legend_elements = [
                Patch(facecolor='steelblue', edgecolor='black', label='Executables'),
                Patch(facecolor='coral', edgecolor='black', label='Assembly Files')
            ]
            ax1.legend(handles=legend_elements, loc='upper right')
            
            # Second subplot: Called functions bar chart
            ax2 = plt.subplot(2, 1, 2)
            
            if function_call_count:
                # Sort functions by frequency (most called first), then alphabetically
                sorted_funcs = sorted(function_call_count.items(), key=lambda x: (-x[1], x[0]))
                
                # Limit to top N functions for readability (or show all if not too many)
                max_funcs_to_show = 50
                if len(sorted_funcs) > max_funcs_to_show:
                    sorted_funcs = sorted_funcs[:max_funcs_to_show]
                    print(f"Warning: Showing top {max_funcs_to_show} most frequently called functions (out of {len(function_call_count)} total).", file=sys.stderr)
                
                func_names = [func[0] for func in sorted_funcs]
                func_counts = [func[1] for func in sorted_funcs]
                
                # Get SIMD register counts for each function
                func_simd_counts = []
                for func_name in func_names:
                    regs = called_func_registers.get(func_name, set())
                    func_simd_counts.append(len(regs))
                
                # Create bar chart
                bars2 = ax2.bar(range(len(func_names)), func_counts, color='lightgreen', edgecolor='black')
                
                # Add value labels on bars (showing both file count and SIMD register count)
                for i, (bar, count, simd_count) in enumerate(zip(bars2, func_counts, func_simd_counts)):
                    label_text = f"{count}\n({simd_count} SIMD)"
                    ax2.text(bar.get_x() + bar.get_width()/2, bar.get_height() + 0.05,
                            label_text, ha='center', va='bottom', fontsize=7, fontweight='bold')
                
                ax2.set_xlabel('Called Function', fontsize=12)
                ax2.set_ylabel('Number of Files Calling This Function', fontsize=12)
                ax2.set_title('Called Functions (Callstack) - Top number: files calling, Bottom: SIMD registers used', 
                            fontsize=12, fontweight='bold')
                ax2.set_xticks(range(len(func_names)))
                ax2.set_xticklabels(func_names, rotation=45, ha='right')
                ax2.grid(axis='y', alpha=0.3, linestyle='--')
            else:
                ax2.text(0.5, 0.5, 'No function calls found', transform=ax2.transAxes,
                        fontsize=12, ha='center', va='center')
                ax2.set_title('Called Functions (Callstack)', fontsize=14, fontweight='bold')
            
            plt.tight_layout()
            
            # Try to show the plot, fallback to saving if display fails
            try:
                plt.show()
            except Exception as e:
                # Display failed, try to save instead
                output_file = 'simd_register_usage.png'
                plt.savefig(output_file, dpi=150, bbox_inches='tight')
                print(f"\nDisplay unavailable. Plot saved to {output_file}", file=sys.stderr)
                plt.close()
        except Exception as e:
            print(f"Error creating visualization: {e}", file=sys.stderr)
            print("Continuing without visualization...", file=sys.stderr)
    
    # Print all functions using SIMD registers
    all_functions_with_simd = []
    for file_path in results.keys():
        if file_path in file_info and 'functions' in file_info[file_path]:
            functions = file_info[file_path]['functions']
            if functions:
                for func_name, registers in functions.items():
                    all_functions_with_simd.append((file_path, func_name, registers))
    
    if all_functions_with_simd:
        print("\n" + "=" * 80)
        print("Functions Using SIMD Registers:")
        print("=" * 80)
        
        def sort_key(reg):
            """Sort registers by type (xmm, ymm, zmm, mm) then by number."""
            reg_lower = reg.lower()
            if reg_lower.startswith('xmm'):
                type_order = 0
                num_match = re.search(r'\d+', reg_lower)
                num = int(num_match.group()) if num_match else 999
            elif reg_lower.startswith('ymm'):
                type_order = 1
                num_match = re.search(r'\d+', reg_lower)
                num = int(num_match.group()) if num_match else 999
            elif reg_lower.startswith('zmm'):
                type_order = 2
                num_match = re.search(r'\d+', reg_lower)
                num = int(num_match.group()) if num_match else 999
            elif reg_lower.startswith('mm'):
                type_order = 3
                num_match = re.search(r'\d+', reg_lower)
                num = int(num_match.group()) if num_match else 999
            else:
                type_order = 4
                num = 999
            return (type_order, num)
        
        # Group by file
        functions_by_file = {}
        for file_path, func_name, registers in all_functions_with_simd:
            if file_path not in functions_by_file:
                functions_by_file[file_path] = []
            functions_by_file[file_path].append((func_name, registers))
        
        # Print grouped by file
        for file_path in sorted(functions_by_file.keys()):
            funcs = sorted(functions_by_file[file_path], key=lambda x: x[0])  # Sort by function name
            print(f"\n{file_path}:")
            for func_name, registers in funcs:
                sorted_regs = sorted(registers, key=sort_key)
                regs_str = ', '.join(sorted_regs)
                print(f"  {func_name}: {regs_str} ({len(registers)} register{'s' if len(registers) != 1 else ''})")
        
        print(f"\nTotal: {len(all_functions_with_simd)} function(s) using SIMD registers")
    
    # Print all functions not using SIMD registers
    all_functions_without_simd = []
    for file_path in results.keys():
        if file_path in file_info and 'functions_without_simd' in file_info[file_path]:
            funcs_without_simd = file_info[file_path]['functions_without_simd']
            if funcs_without_simd:
                for func_name in funcs_without_simd:
                    all_functions_without_simd.append((file_path, func_name))
    
    if all_functions_without_simd:
        print("\n" + "=" * 80)
        print("Functions Not Using SIMD Registers:")
        print("=" * 80)
        
        # Group by file
        functions_by_file = {}
        for file_path, func_name in all_functions_without_simd:
            if file_path not in functions_by_file:
                functions_by_file[file_path] = []
            functions_by_file[file_path].append(func_name)
        
        # Print grouped by file
        for file_path in sorted(functions_by_file.keys()):
            funcs = sorted(functions_by_file[file_path])
            print(f"\n{file_path}:")
            # Print in columns for better readability
            cols = 4
            for i in range(0, len(funcs), cols):
                chunk = funcs[i:i+cols]
                print("  " + ", ".join(f"{func:30s}" for func in chunk))
        
        print(f"\nTotal: {len(all_functions_without_simd)} function(s) not using SIMD registers")


if __name__ == '__main__':
    main()

