# musl Optimization Benchmark Script

This script benchmarks the optimized musl libc (with SIMD optimizations) against the original musl implementation.

## What it does

1. **Builds two versions of musl:**
   - Original: Uses C implementations of `memcmp` and `strcmp`
   - Optimized: Uses SIMD-optimized assembly versions

2. **Runs benchmarks:**
   - `memcmp`: Memory comparison at various sizes
   - `strcmp`: String comparison at various sizes
   - `ctype`: Character classification (optional)

3. **Visualizes results:**
   - Performance comparison plots
   - Speedup analysis
   - Summary statistics

## Requirements

- Python 3 with matplotlib
- GCC compiler
- musl source code (in `./musl` directory)
- Build tools (make, etc.)

## Usage

### Basic usage:

```bash
# Run full benchmark (builds both versions and runs tests)
python3 benchmark_musl_optimizations.py
```

### Skip build (if already built):

```bash
# If you've already built both versions
python3 benchmark_musl_optimizations.py --skip-build
```

### Manual build (for testing):

```bash
# Test the build process
./test_musl_build.sh
```

## How it works

1. **Build Original musl:**
   - Temporarily disables optimized `.s` files (renames them)
   - Builds musl, which falls back to C implementations
   - Installs to `/tmp/musl-original`

2. **Build Optimized musl:**
   - Re-enables optimized `.s` files
   - Builds musl with SIMD optimizations
   - Installs to `/tmp/musl-optimized`

3. **Benchmark:**
   - Compiles test programs with each musl version
   - Runs performance tests
   - Collects timing data

4. **Visualize:**
   - Creates comparison plots
   - Calculates speedup ratios
   - Saves results to `musl_optimization_benchmark.png`

## Output

The script generates:
- Console output with timing results
- `musl_optimization_benchmark.png` - Visualization with 4 plots:
  - `memcmp` performance comparison
  - `strcmp` performance comparison  
  - Speedup analysis
  - Summary statistics table

## Expected Results

Based on the optimizations:
- **memcmp**: 3-5x speedup for large aligned comparisons
- **strcmp**: 2-4x speedup for aligned strings
- Results vary based on data size and alignment

## Troubleshooting

### Build fails:
- Check that you have all build dependencies installed
- Verify musl source code is in `./musl`
- Try building manually: `cd musl && ./configure && make`

### Compilation fails:
- Ensure musl-gcc wrapper is installed (should be in `{prefix}/bin/musl-gcc`)
- Check that musl libraries are installed correctly

### Benchmarks fail:
- Verify test executables are being created
- Check that static linking is working
- Try running a test executable manually

## Notes

- The script automatically cleans up temporary build directories on exit
- Build process takes 5-10 minutes depending on system
- Benchmark runs take 1-5 minutes depending on test sizes
- Results are saved to `musl_optimization_benchmark.png`

