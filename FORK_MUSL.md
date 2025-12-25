# How to Fork musl libc

This guide shows how to fork the musl libc project, set up a development environment, and start making modifications.

## What is musl?

musl is a lightweight, fast, and standards-compliant C standard library implementation for Linux-based systems. It's designed to be simple, correct, and efficient.

**Official website:** https://www.musl-libc.org/  
**Official repository:** git://git.musl-libc.org/musl  
**GitHub mirror:** https://github.com/ifduyue/musl (unofficial)

## Prerequisites

```bash
# Install build tools
sudo apt-get update
sudo apt-get install -y build-essential git make gcc

# Verify GCC installation
gcc --version
```

## Step 1: Fork musl

### Option A: Fork on GitHub (Recommended for Collaboration)

1. **Find a GitHub mirror:**
   - Visit https://github.com/ifduyue/musl (unofficial mirror)
   - Or search for "musl libc" on GitHub

2. **Fork the repository:**
   - Click the "Fork" button on the GitHub page
   - This creates a copy under your GitHub account

3. **Clone your fork:**
   ```bash
   git clone https://github.com/YOUR_USERNAME/musl.git
   cd musl
   ```

4. **Add upstream remote:**
   ```bash
   # Add the official musl repository as upstream
   git remote add upstream git://git.musl-libc.org/musl
   
   # Or if using GitHub mirror:
   git remote add upstream https://github.com/ifduyue/musl.git
   
   # Verify remotes
   git remote -v
   ```

### Option B: Clone Official Repository Directly

```bash
# Clone the official musl repository
git clone git://git.musl-libc.org/musl
cd musl

# Create your own remote repository on GitHub/GitLab
# Then add it as a remote:
git remote add origin https://github.com/YOUR_USERNAME/musl.git
```

### Option C: Create Fork from Scratch

```bash
# Clone official repository
git clone git://git.musl-libc.org/musl
cd musl

# Create a new branch for your fork
git checkout -b my-fork

# Make your changes...

# Push to your own repository
git remote add origin https://github.com/YOUR_USERNAME/musl.git
git push -u origin my-fork
```

## Step 2: Configure Build Environment

### Basic Configuration

```bash
# Navigate to musl directory
cd musl

# Configure with default settings (installs to /usr/local/musl)
./configure

# Or specify a custom prefix (recommended for development)
./configure --prefix=/usr/local/musl-dev

# Or install to a local directory (no sudo required)
./configure --prefix=$HOME/musl-install
```

### Configuration Options

```bash
# See all available options
./configure --help

# Common options:
./configure \
    --prefix=/usr/local/musl \
    --enable-debug \
    --enable-warnings
```

### Cross-Compilation

```bash
# For ARM
./configure --target=arm-linux-musleabihf

# For RISC-V
./configure --target=riscv64-linux-musl

# For x86_64 (default)
./configure --target=x86_64-linux-musl
```

## Step 3: Build musl

```bash
# Build musl
make -j$(nproc)

# Or specify number of jobs
make -j4

# This creates:
# - lib/libc.a (static library)
# - lib/libc.so (shared library)
# - include/ (header files)
```

**Build time:** 1-5 minutes depending on your system

## Step 4: Install musl

### Option A: Install to System (Requires sudo)

```bash
# Install to /usr/local/musl (or your configured prefix)
sudo make install

# This installs:
# - /usr/local/musl/lib/libc.a
# - /usr/local/musl/lib/libc.so
# - /usr/local/musl/include/*.h
```

### Option B: Install to Local Directory (No sudo)

```bash
# If you configured with --prefix=$HOME/musl-install
make install

# This installs to $HOME/musl-install/
```

## Step 5: Test Your Build

### Simple Test Program

```bash
# Create a test program
cat > test_musl.c << 'EOF'
#include <stdio.h>
#include <stdlib.h>

int main() {
    printf("Hello from musl libc!\n");
    printf("Testing malloc...\n");
    void *ptr = malloc(1024);
    if (ptr) {
        printf("malloc() works!\n");
        free(ptr);
    }
    return 0;
}
EOF

# Compile with musl (if installed to system)
gcc -static -o test_musl test_musl.c -L/usr/local/musl/lib -I/usr/local/musl/include

# Or if using local installation
gcc -static -o test_musl test_musl.c -L$HOME/musl-install/lib -I$HOME/musl-install/include

# Run
./test_musl
```

### Run musl Test Suite

```bash
# musl doesn't have a built-in test suite, but you can:
# 1. Compile and run standard C programs
# 2. Use musl's test programs if available
# 3. Test with real applications (Alpine Linux uses musl)
```

## Step 6: Make Your Modifications

### Example: Modify a Function

```bash
# Let's say you want to optimize strcmp
# Find the source file
find . -name "strcmp.c" -o -name "strcmp*.c"

# Edit the file
vim src/string/strcmp.c

# Or for character classification functions
vim src/ctype/isalpha.c
```

### Example: Add a New Feature

```bash
# Create a new source file
vim src/string/my_new_function.c

# Add it to the build system
# Edit Makefile or configure.ac as needed
```

### Build After Changes

```bash
# Rebuild after making changes
make clean
make -j$(nproc)

# Reinstall
make install  # or sudo make install
```

## Step 7: Sync with Upstream

### Fetch Latest Changes

```bash
# Fetch updates from upstream
git fetch upstream

# Check what's new
git log HEAD..upstream/master

# Merge upstream changes into your fork
git checkout master  # or your main branch
git merge upstream/master

# Or rebase your changes on top of upstream
git rebase upstream/master
```

### Resolve Conflicts

```bash
# If there are merge conflicts
git status  # See conflicted files
vim <conflicted-file>  # Resolve conflicts manually
git add <resolved-file>
git commit
```

## Step 8: Commit and Push Your Changes

```bash
# Stage your changes
git add .

# Commit with a descriptive message
git commit -m "Optimize strcmp with packed integer operations"

# Push to your fork
git push origin master  # or your branch name

# If pushing a new branch
git push -u origin my-feature-branch
```

## Step 9: Create Pull Request (If Contributing Back)

If you want to contribute your changes back to musl:

1. **Push your changes to your fork:**
   ```bash
   git push origin my-feature-branch
   ```

2. **Create a Pull Request:**
   - Go to your fork on GitHub
   - Click "New Pull Request"
   - Select your branch
   - Write a clear description of your changes

3. **Note:** musl's official repository uses email-based patches, not GitHub PRs. Check their contribution guidelines.

## Development Workflow

### Typical Workflow

```bash
# 1. Create a feature branch
git checkout -b optimize-ctype

# 2. Make your changes
vim src/ctype/isalpha.c
# ... make modifications ...

# 3. Build and test
make clean
make -j$(nproc)
make install

# 4. Test your changes
./test_musl

# 5. Commit
git add src/ctype/isalpha.c
git commit -m "Optimize isalpha() with packed lookup table"

# 6. Push
git push origin optimize-ctype

# 7. Create PR or send patch via email
```

### Testing Your Changes

```bash
# Compile test programs with your modified musl
gcc -static -o test test.c -L/usr/local/musl/lib -I/usr/local/musl/include

# Run benchmarks
./benchmark_executables_2.py  # If you have benchmark scripts

# Test with real applications
# Compile applications statically linked against your musl
```

## Directory Structure

```
musl/
├── src/           # Source code
│   ├── ctype/     # Character classification
│   ├── string/    # String functions
│   ├── stdio/     # I/O functions
│   ├── stdlib/    # Standard library functions
│   └── ...
├── include/       # Header files
├── lib/           # Compiled libraries
├── configure      # Configuration script
├── Makefile       # Build system
└── INSTALL        # Installation instructions
```

## Common Use Cases

### Use Case 1: Optimize Character Classification

Based on your `MUSL_PACKED_INTEGER_OPTIMIZATION.md`:

```bash
# Edit character classification functions
vim src/ctype/isalpha.c
vim src/ctype/isdigit.c
# ... implement packed lookup tables ...

# Rebuild
make clean && make -j$(nproc) && make install
```

### Use Case 2: Add New Functions

```bash
# Add a new utility function
vim src/string/my_function.c
vim include/string.h  # Add declaration

# Update build system if needed
vim Makefile
```

### Use Case 3: Fix Bugs

```bash
# Find and fix a bug
git log --all --grep="bug"  # Search commit history
vim src/<relevant-file>.c

# Test the fix
make clean && make -j$(nproc) && make install
./test_program
```

## Integration with Buildroot

If you want to use your musl fork with Buildroot:

```bash
# In your Buildroot directory
cd buildroot-2023.11

# Create a local.mk file
cat > local.mk << 'EOF'
MUSL_OVERRIDE_SRCDIR = /path/to/your/musl/fork
EOF

# Or modify package/musl/musl.mk to point to your fork
```

## Troubleshooting

### Build Fails

```bash
# Clean and rebuild
make clean
make distclean  # If available
./configure
make -j$(nproc)
```

### Linker Errors

```bash
# Make sure you're linking against the right musl
gcc -static -v test.c -L/usr/local/musl/lib 2>&1 | grep "library"

# Check library paths
ldconfig -p | grep musl
```

### Header File Not Found

```bash
# Specify include path explicitly
gcc -I/usr/local/musl/include test.c

# Or set environment variable
export C_INCLUDE_PATH=/usr/local/musl/include:$C_INCLUDE_PATH
```

### Conflicts with System libc

```bash
# Use static linking to avoid conflicts
gcc -static test.c -L/usr/local/musl/lib

# Or use musl-gcc wrapper if available
/usr/local/musl/bin/musl-gcc test.c
```

## Resources

- **Official musl website:** https://www.musl-libc.org/
- **Official repository:** git://git.musl-libc.org/musl
- **Documentation:** https://www.musl-libc.org/documentation.html
- **FAQ:** https://www.musl-libc.org/faq.html
- **Wiki:** https://wiki.musl-libc.org/
- **Mailing list:** https://www.openwall.com/lists/musl/

## Next Steps

1. **Read the source code:** Start with simple functions like `strlen()` or `isalpha()`
2. **Study the architecture:** Understand how musl is organized
3. **Make small changes:** Start with optimizations or bug fixes
4. **Test thoroughly:** Ensure your changes don't break compatibility
5. **Document your changes:** Write clear commit messages and comments

## Example: Fork for Packed Integer Optimization

Based on your optimization research:

```bash
# 1. Fork musl
git clone git://git.musl-libc.org/musl
cd musl
git checkout -b packed-integer-optimization

# 2. Modify character classification
vim src/ctype/isalpha.c
# Implement packed lookup table (see MUSL_PACKED_INTEGER_OPTIMIZATION.md)

# 3. Build and test
./configure --prefix=$HOME/musl-optimized
make -j$(nproc)
make install

# 4. Benchmark
# Use your benchmark_executables_2.py with the new musl

# 5. Commit
git add src/ctype/
git commit -m "Optimize character classification with packed lookup tables"

# 6. Push to your fork
git remote add origin https://github.com/YOUR_USERNAME/musl.git
git push -u origin packed-integer-optimization
```

## Contributing Back to musl

musl uses email-based patch submission:

1. **Format your patch:**
   ```bash
   git format-patch upstream/master
   ```

2. **Send to musl mailing list:**
   - Subscribe: https://www.openwall.com/lists/musl/
   - Send patches to: musl@lists.openwall.com

3. **Follow musl's coding style:**
   - Read existing code
   - Match the style
   - Keep it simple and correct

