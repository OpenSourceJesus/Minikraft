#!/usr/bin/env python3
"""
Benchmark script to compare packet send/receive speeds between
--minikraft and regular Linux kernel modes.

Usage:
    sudo python3 benchmark_packets.py [options]

Options:
    --packets N     Number of packets to send per test (default: 50)
    --runs N        Number of test runs per configuration (default: 3)
    --system-qemu   Use system QEMU instead of qemu-10.2.0 (default)
    --no-system-qemu  Use qemu-10.2.0 build instead of system QEMU
    --host HOST     Target host IP (default: 192.168.100.2 for TAP)
    --port PORT     Target port (default: 8080)
    --delay SEC     Delay between packets in seconds (default: 0.01)
    --timeout SEC   Timeout for each packet (default: 2.0)
    --output FILE   Output file for the plot (default: packet_benchmark.png)
"""

import subprocess
import sys
import os
import re
import time
import argparse
import statistics
from collections import defaultdict

# Check for required modules and try alternative Python if needed
try:
    import matplotlib.pyplot as plt
    import numpy as np
except ImportError:
    # Try to find a Python with matplotlib
    python_candidates = ['/usr/bin/python3', '/usr/local/bin/python3']
    python_found = None
    
    for python_path in python_candidates:
        if os.path.exists(python_path):
            try:
                result = subprocess.run(
                    [python_path, '-c', 'import matplotlib; import numpy'],
                    capture_output=True,
                    timeout=2
                )
                if result.returncode == 0:
                    python_found = python_path
                    break
            except:
                continue
    
    if python_found:
        print(f"ERROR: matplotlib/numpy not available for {sys.executable}")
        print(f"\nFound matplotlib/numpy at: {python_found}")
        print(f"\nPlease run the script with:")
        print(f"  sudo {python_found} benchmark_packets.py")
        sys.exit(1)
    else:
        print("ERROR: Required Python modules not found.")
        print(f"Python executable: {sys.executable}")
        print("\nTo install the required modules, run:")
        print(f"  {sys.executable} -m pip install matplotlib numpy --user")
        print("\nOr if using system packages:")
        print("  sudo apt-get install python3-matplotlib python3-numpy")
        print("\nAlternatively, if you have matplotlib in another Python installation,")
        print("run this script with that Python explicitly:")
        print("  sudo /usr/bin/python3 benchmark_packets.py")
        sys.exit(1)

# Default values
DEFAULT_PACKETS = 50
DEFAULT_RUNS = 3
DEFAULT_HOST = "192.168.100.2"
DEFAULT_PORT = 8080
DEFAULT_DELAY = 0.01
DEFAULT_TIMEOUT = 2.0
DEFAULT_OUTPUT = "packet_benchmark.png"

def parse_timing_output(output):
    """Parse timing data from test_echo_server output."""
    timings = []
    for line in output.split('\n'):
        if '[TIMING]' in line:
            # Parse: [TIMING] packet=1 send_time=123.456 recv_time=123.789 latency_us=333.0 bytes=25 [timeout=1|error=1]
            # The regex allows for optional timeout/error flags at the end
            match = re.search(r'packet=(\d+)\s+send_time=([\d.]+)\s+recv_time=([\d.]+)\s+latency_us=([\d.]+)\s+bytes=(\d+)', line)
            if match:
                packet_num = int(match.group(1))
                send_time = float(match.group(2))
                recv_time = float(match.group(3))
                latency_us = float(match.group(4))
                bytes_sent = int(match.group(5))
                # Check for timeout or error flags
                has_timeout = 'timeout=1' in line
                has_error = 'error=1' in line
                timings.append({
                    'packet': packet_num,
                    'send_time': send_time,
                    'recv_time': recv_time,
                    'latency_us': latency_us,
                    'latency_ms': latency_us / 1000.0,
                    'bytes': bytes_sent,
                    'timeout': has_timeout,
                    'error': has_error
                })
    return timings

def run_test_command(cmd):
    """Run a test command and capture output."""
    print(f"Running: {' '.join(cmd)}")
    try:
        result = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            # timeout=timeout,
            check=False
        )
        return result.stdout, result.stderr, result.returncode
    # except subprocess.TimeoutExpired:
    #     print(f"  ERROR: Command timed out after {timeout} seconds")
    #     return "", "", -1
    except Exception as e:
        print(f"  ERROR: {e}")
        return "", "", -1

def wait_for_qemu(max_wait=10):
    """Wait for QEMU to start up."""
    print("  Waiting for QEMU to start...")
    time.sleep(max_wait)

def run_benchmark(config_name, use_minikraft, num_packets, num_runs, host, port, delay, timeout, minikraft_path=None, enable_logging=False, system_qemu=False):
    """Run benchmark for a specific configuration."""
    print(f"\n{'='*70}")
    print(f"Benchmarking: {config_name}")
    print(f"{'='*70}")
    
    all_timings = []
    
    for run in range(1, num_runs + 1):
        print(f"\nRun {run}/{num_runs}")
        
        # Build command
        # Note: mklinux.py automatically adds host and port, so we only pass options
        cmd = ['sudo', 'python3', 'mklinux.py', '--run', '--tap', '--nographic', '--echo']
        if system_qemu:
            cmd.append('--system-qemu')
        if use_minikraft:
            cmd.append('--minikraft')
            if minikraft_path:
                cmd.extend(['--minikraft-path', minikraft_path])
            if enable_logging:
                cmd.append('--enable-logging')
        cmd.extend(['@test_echo_server.c', '--packets', str(num_packets),
                   '--delay', str(delay), '--timeout', str(timeout), '--verbose'])
        
        # Run command
        stdout, stderr, returncode = run_test_command(cmd)
        
        if returncode != 0:
            # For minikraft, exit on build failures (but not warnings)
            if use_minikraft:
                # Check for warnings and errors (case-insensitive, like mklinux.py does)
                combined_output = (stderr + stdout).lower()
                
                # Check for warnings
                has_warning = any(kw in combined_output for kw in [
                    'warning:', 'warning ', 'warning:', 'warning[', 'warning(',
                    '[-w', '[-warn', 'unused', 'implicit', 'deprecated',
                    'note:', 'note ', 'suggest', 'maybe-uninitialized',
                    'comparison', 'sign-compare', 'uninitialized', 'format='
                ])
                
                # Check for actual errors (not warnings)
                has_error = any(kw in combined_output for kw in [
                    'fatal error:', 'error:', 'cannot open', 'permission denied', 
                    'no such file', 'undefined reference', 'undefined symbol',
                    'collect2: error', 'ld: error', 'multiple definition of',
                    'undefined reference to', 'cannot find -l', 'no input files',
                    'failed to build', 'build failed'
                ])
                
                # CRITICAL: Warnings should NEVER stop the build
                # Only exit on actual build failures (errors without warnings, or errors that are critical)
                if has_error and not has_warning:
                    # Real error with no warnings - this is a build failure
                    print(f"\nERROR: Minikraft build failed with exit code: {returncode}")
                    if stderr:
                        print(f"\nstderr:\n{stderr}")
                    if stdout:
                        print(f"\nstdout:\n{stdout[:1000]}")
                    print("\nExiting benchmark due to minikraft build failure.")
                    sys.exit(1)
                elif has_warning:
                    # Warnings are OK - continue (even if returncode != 0)
                    # Suppress warning output to keep benchmark output clean
                    # Only show a brief note that warnings occurred
                    pass  # Don't print anything - warnings are expected and not interesting
                # else: no clear error or warning - continue anyway (build might have succeeded)
            else:
                # For non-minikraft runs, show warnings normally
                print(f"  WARNING: Command returned non-zero exit code: {returncode}")
                if stderr:
                    print(f"  stderr: {stderr[:500]}")
        
        # Parse timing data
        timings = parse_timing_output(stdout)
        if timings:
            print(f"  Collected {len(timings)} packet timings")
            # Check if all packets timed out (might indicate echo server not running)
            all_timeout = all(t.get('timeout', False) for t in timings)
            if all_timeout and len(timings) > 0:
                print(f"  WARNING: All {len(timings)} packets timed out - echo server may not be running")
            all_timings.append(timings)
        else:
            print(f"  WARNING: No timing data found in output")
            if stdout:
                print(f"  stdout preview: {stdout[:500]}")
        
        # Small delay between runs
        if run < num_runs:
            time.sleep(2)
    
    return all_timings

def calculate_statistics(timings_list):
    """Calculate statistics from multiple runs."""
    if not timings_list:
        return None
    
    # Flatten all timings from all runs
    all_latencies = []
    all_bytes = []
    packets_per_second = []
    total_collected = 0
    total_timeout = 0
    total_error = 0
    
    for run_timings in timings_list:
        if not run_timings:
            continue
        
        total_collected += len(run_timings)
        
        # Filter out packets that failed (timeout or error)
        successful_timings = [t for t in run_timings if not t.get('timeout', False) and not t.get('error', False)]
        total_timeout += sum(1 for t in run_timings if t.get('timeout', False))
        total_error += sum(1 for t in run_timings if t.get('error', False))
        
        if not successful_timings:
            continue
        
        # Calculate latency statistics for this run (only successful packets)
        run_latencies = [t['latency_ms'] for t in successful_timings]
        all_latencies.extend(run_latencies)
        all_bytes.extend([t['bytes'] for t in successful_timings])
        
        # Calculate packets per second for this run (only successful packets)
        if len(successful_timings) > 1:
            first_packet = successful_timings[0]
            last_packet = successful_timings[-1]
            duration_sec = (last_packet['recv_time'] - first_packet['send_time']) / 1000.0
            if duration_sec > 0:
                pps = len(successful_timings) / duration_sec
                packets_per_second.append(pps)
    
    if not all_latencies:
        return None
    
    stats = {
        'latencies_ms': all_latencies,
        'bytes': all_bytes,
        'packets_per_second': packets_per_second,
        'mean_latency_ms': statistics.mean(all_latencies),
        'median_latency_ms': statistics.median(all_latencies),
        'min_latency_ms': min(all_latencies),
        'max_latency_ms': max(all_latencies),
        'stdev_latency_ms': statistics.stdev(all_latencies) if len(all_latencies) > 1 else 0,
        'mean_pps': statistics.mean(packets_per_second) if packets_per_second else 0,
        'total_packets': len(all_latencies),
        'total_collected': total_collected,
        'total_timeout': total_timeout,
        'total_error': total_error,
        'total_bytes': sum(all_bytes),
    }
    
    return stats

def create_visualizations(minikraft_stats, regular_stats, output_file):
    """Create matplotlib visualizations comparing the two configurations."""
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    fig.suptitle('Packet Performance Benchmark: Minikraft vs Regular Linux', fontsize=16, fontweight='bold')
    
    # 1. Latency comparison (box plot)
    ax1 = axes[0, 0]
    data_to_plot = []
    labels = []
    if minikraft_stats and minikraft_stats['latencies_ms']:
        data_to_plot.append(minikraft_stats['latencies_ms'])
        labels.append('Minikraft')
    if regular_stats and regular_stats['latencies_ms']:
        data_to_plot.append(regular_stats['latencies_ms'])
        labels.append('Regular Linux')
    
    if data_to_plot:
        bp = ax1.boxplot(data_to_plot, labels=labels, patch_artist=True)
        colors = ['#3498db', '#e74c3c']
        for patch, color in zip(bp['boxes'], colors[:len(bp['boxes'])]):
            patch.set_facecolor(color)
            patch.set_alpha(0.7)
        ax1.set_ylabel('Latency (ms)', fontsize=12)
        ax1.set_title('Packet Latency Distribution', fontsize=13, fontweight='bold')
        ax1.grid(True, alpha=0.3)
    
    # 2. Mean latency comparison (bar chart)
    ax2 = axes[0, 1]
    if minikraft_stats and regular_stats:
        means = []
        stds = []
        labels_bar = []
        if minikraft_stats:
            means.append(minikraft_stats['mean_latency_ms'])
            stds.append(minikraft_stats['stdev_latency_ms'])
            labels_bar.append('Minikraft')
        if regular_stats:
            means.append(regular_stats['mean_latency_ms'])
            stds.append(regular_stats['stdev_latency_ms'])
            labels_bar.append('Regular Linux')
        
        x_pos = np.arange(len(labels_bar))
        bars = ax2.bar(x_pos, means, yerr=stds, capsize=5, alpha=0.7, color=colors[:len(means)])
        ax2.set_ylabel('Mean Latency (ms)', fontsize=12)
        ax2.set_title('Mean Latency with Standard Deviation', fontsize=13, fontweight='bold')
        ax2.set_xticks(x_pos)
        ax2.set_xticklabels(labels_bar)
        ax2.grid(True, alpha=0.3, axis='y')
        
        # Add value labels on bars
        for i, (bar, mean, std) in enumerate(zip(bars, means, stds)):
            height = bar.get_height()
            ax2.text(bar.get_x() + bar.get_width()/2., height + std,
                    f'{mean:.2f}ms\n±{std:.2f}ms',
                    ha='center', va='bottom', fontsize=10)
    
    # 3. Packets per second comparison
    ax3 = axes[1, 0]
    if minikraft_stats and regular_stats:
        pps_data = []
        pps_labels = []
        if minikraft_stats and minikraft_stats['packets_per_second']:
            pps_data.append(minikraft_stats['packets_per_second'])
            pps_labels.append('Minikraft')
        if regular_stats and regular_stats['packets_per_second']:
            pps_data.append(regular_stats['packets_per_second'])
            pps_labels.append('Regular Linux')
        
        if pps_data:
            bp_pps = ax3.boxplot(pps_data, labels=pps_labels, patch_artist=True)
            for patch, color in zip(bp_pps['boxes'], colors[:len(bp_pps['boxes'])]):
                patch.set_facecolor(color)
                patch.set_alpha(0.7)
            ax3.set_ylabel('Packets per Second', fontsize=12)
            ax3.set_title('Throughput (Packets/Second)', fontsize=13, fontweight='bold')
            ax3.grid(True, alpha=0.3)
    
    # 4. Summary statistics table
    ax4 = axes[1, 1]
    ax4.axis('off')
    
    # Create summary table
    table_data = []
    headers = ['Metric', 'Minikraft', 'Regular Linux']
    
    if minikraft_stats and regular_stats:
        table_data.append(['Mean Latency (ms)', 
                          f"{minikraft_stats['mean_latency_ms']:.2f}",
                          f"{regular_stats['mean_latency_ms']:.2f}"])
        table_data.append(['Median Latency (ms)',
                          f"{minikraft_stats['median_latency_ms']:.2f}",
                          f"{regular_stats['median_latency_ms']:.2f}"])
        table_data.append(['Min Latency (ms)',
                          f"{minikraft_stats['min_latency_ms']:.2f}",
                          f"{regular_stats['min_latency_ms']:.2f}"])
        table_data.append(['Max Latency (ms)',
                          f"{minikraft_stats['max_latency_ms']:.2f}",
                          f"{regular_stats['max_latency_ms']:.2f}"])
        table_data.append(['Std Dev (ms)',
                          f"{minikraft_stats['stdev_latency_ms']:.2f}",
                          f"{regular_stats['stdev_latency_ms']:.2f}"])
        table_data.append(['Mean PPS',
                          f"{minikraft_stats['mean_pps']:.1f}",
                          f"{regular_stats['mean_pps']:.1f}"])
        table_data.append(['Total Packets',
                          f"{minikraft_stats['total_packets']}",
                          f"{regular_stats['total_packets']}"])
        
        table = ax4.table(cellText=table_data, colLabels=headers,
                         cellLoc='center', loc='center',
                         colWidths=[0.4, 0.3, 0.3])
        table.auto_set_font_size(False)
        table.set_fontsize(10)
        table.scale(1, 2)
        
        # Style header row
        for i in range(len(headers)):
            table[(0, i)].set_facecolor('#34495e')
            table[(0, i)].set_text_props(weight='bold', color='white')
        
        # Style data rows
        for i in range(1, len(table_data) + 1):
            for j in range(len(headers)):
                if j > 0:  # Color code the data columns
                    if j == 1:
                        table[(i, j)].set_facecolor('#ecf0f1')
                    else:
                        table[(i, j)].set_facecolor('#f8f9fa')
        
        ax4.set_title('Summary Statistics', fontsize=13, fontweight='bold', pad=20)
    
    plt.tight_layout()
    plt.savefig(output_file, dpi=300, bbox_inches='tight')
    print(f"\n✓ Benchmark visualization saved to: {output_file}")
    return fig

def main():
    parser = argparse.ArgumentParser(
        description='Benchmark packet send/receive speeds: Minikraft vs Regular Linux',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog=__doc__
    )
    parser.add_argument('--packets', type=int, default=DEFAULT_PACKETS,
                       help=f'Number of packets per test (default: {DEFAULT_PACKETS})')
    parser.add_argument('--runs', type=int, default=DEFAULT_RUNS,
                       help=f'Number of test runs per configuration (default: {DEFAULT_RUNS})')
    parser.add_argument('--host', type=str, default=DEFAULT_HOST,
                       help=f'Target host IP (default: {DEFAULT_HOST})')
    parser.add_argument('--port', type=int, default=DEFAULT_PORT,
                       help=f'Target port (default: {DEFAULT_PORT})')
    parser.add_argument('--delay', type=float, default=DEFAULT_DELAY,
                       help=f'Delay between packets in seconds (default: {DEFAULT_DELAY})')
    parser.add_argument('--timeout', type=float, default=DEFAULT_TIMEOUT,
                       help=f'Timeout for each packet (default: {DEFAULT_TIMEOUT})')
    parser.add_argument('--output', type=str, default=DEFAULT_OUTPUT,
                       help=f'Output file for plot (default: {DEFAULT_OUTPUT})')
    parser.add_argument('--minikraft-path', type=str, default=None,
                       help='Path to custom minikraft executable (skips build)')
    parser.add_argument('--enable-logging', '--log', action='store_true',
                       help='Enable logging in minikraft (adds -DENABLE_LOGGING compiler flag)')
    parser.add_argument('--system-qemu', action='store_true', default=True,
                       help='Use system QEMU instead of qemu-10.2.0 (default: True)')
    parser.add_argument('--no-system-qemu', dest='system_qemu', action='store_false',
                       help='Use qemu-10.2.0 build instead of system QEMU')
    
    args = parser.parse_args()
    
    # Check if running as root
    if os.geteuid() != 0:
        print("ERROR: This script must be run with sudo")
        print("Usage: sudo python3 benchmark_packets.py [options]")
        sys.exit(1)
    
    # Check if mklinux.py exists
    if not os.path.isfile('mklinux.py'):
        print("ERROR: mklinux.py not found in current directory")
        sys.exit(1)
    
    # Check if test_echo_server.c exists
    if not os.path.isfile('test_echo_server.c'):
        print("ERROR: test_echo_server.c not found in current directory")
        sys.exit(1)
    
    print("="*70)
    print("Packet Performance Benchmark")
    print("="*70)
    print(f"Packets per test: {args.packets}")
    print(f"Test runs per configuration: {args.runs}")
    print(f"Target: {args.host}:{args.port}")
    print(f"Delay between packets: {args.delay}s")
    print(f"Timeout: {args.timeout}s")
    print(f"Output file: {args.output}")
    print(f"QEMU: {'system' if args.system_qemu else 'qemu-10.2.0'}")
    print("="*70)
    
    # Run benchmark for Minikraft
    minikraft_timings = run_benchmark(
        "Minikraft (--minikraft --tap)",
        use_minikraft=True,
        num_packets=args.packets,
        num_runs=args.runs,
        host=args.host,
        port=args.port,
        delay=args.delay,
        timeout=args.timeout,
        minikraft_path=args.minikraft_path,
        enable_logging=args.enable_logging,
        system_qemu=args.system_qemu
    )
    
    # Run benchmark for Regular Linux
    regular_timings = run_benchmark(
        "Regular Linux (--tap only)",
        use_minikraft=False,
        num_packets=args.packets,
        num_runs=args.runs,
        host=args.host,
        port=args.port,
        delay=args.delay,
        timeout=args.timeout,
        system_qemu=args.system_qemu
    )
    
    # Calculate statistics
    print("\n" + "="*70)
    print("Calculating Statistics")
    print("="*70)
    
    minikraft_stats = calculate_statistics(minikraft_timings)
    regular_stats = calculate_statistics(regular_timings)
    
    def _print_total_packets(stats):
        total = stats['total_packets']
        collected = stats.get('total_collected', total)
        timeout = stats.get('total_timeout', 0)
        err = stats.get('total_error', 0)
        if collected > total:
            filtered = collected - total
            parts = [f"  Total packets: {total} successful"]
            if timeout or err:
                details = []
                if timeout:
                    details.append(f"{timeout} timeout")
                if err:
                    details.append(f"{err} error")
                parts.append(f" ({filtered} filtered: {', '.join(details)})")
            parts.append(f" of {collected} collected")
            print("".join(parts))
        else:
            print(f"  Total packets: {total}")

    if minikraft_stats:
        print("\nMinikraft Statistics:")
        print(f"  Mean latency: {minikraft_stats['mean_latency_ms']:.2f} ms")
        print(f"  Median latency: {minikraft_stats['median_latency_ms']:.2f} ms")
        print(f"  Min/Max latency: {minikraft_stats['min_latency_ms']:.2f} / {minikraft_stats['max_latency_ms']:.2f} ms")
        print(f"  Std deviation: {minikraft_stats['stdev_latency_ms']:.2f} ms")
        print(f"  Mean packets/sec: {minikraft_stats['mean_pps']:.1f}")
        _print_total_packets(minikraft_stats)
    
    if regular_stats:
        print("\nRegular Linux Statistics:")
        print(f"  Mean latency: {regular_stats['mean_latency_ms']:.2f} ms")
        print(f"  Median latency: {regular_stats['median_latency_ms']:.2f} ms")
        print(f"  Min/Max latency: {regular_stats['min_latency_ms']:.2f} / {regular_stats['max_latency_ms']:.2f} ms")
        print(f"  Std deviation: {regular_stats['stdev_latency_ms']:.2f} ms")
        print(f"  Mean packets/sec: {regular_stats['mean_pps']:.1f}")
        _print_total_packets(regular_stats)
    
    # Create visualizations
    if minikraft_stats or regular_stats:
        print("\n" + "="*70)
        print("Generating Visualizations")
        print("="*70)
        create_visualizations(minikraft_stats, regular_stats, args.output)
    else:
        print("\nERROR: No timing data collected. Cannot generate visualizations.")
        sys.exit(1)
    
    # Print comparison
    if minikraft_stats and regular_stats:
        print("\n" + "="*70)
        print("Comparison Summary")
        print("="*70)
        latency_diff = minikraft_stats['mean_latency_ms'] - regular_stats['mean_latency_ms']
        latency_pct = (latency_diff / regular_stats['mean_latency_ms']) * 100 if regular_stats['mean_latency_ms'] > 0 else 0
        pps_diff = minikraft_stats['mean_pps'] - regular_stats['mean_pps']
        pps_pct = (pps_diff / regular_stats['mean_pps']) * 100 if regular_stats['mean_pps'] > 0 else 0
        
        print(f"Latency difference: {latency_diff:+.2f} ms ({latency_pct:+.1f}%)")
        if latency_diff < 0:
            print("  → Minikraft is FASTER")
        else:
            print("  → Regular Linux is FASTER")
        
        print(f"Throughput difference: {pps_diff:+.1f} packets/sec ({pps_pct:+.1f}%)")
        if pps_diff > 0:
            print("  → Minikraft has HIGHER throughput")
        else:
            print("  → Regular Linux has HIGHER throughput")
    
    print("\n" + "="*70)
    print("Benchmark Complete!")
    print("="*70)

if __name__ == '__main__':
    main()
