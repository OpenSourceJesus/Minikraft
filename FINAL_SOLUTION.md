# Final Solution - Delete Problematic Patch & Fix Source Directly

## The Problem
Patch 0010 is failing because it expects `#include <sys/time.h>` which isn't in the file (patch 0001 was skipped).

## The Solution: Delete Patch & Fix Source Directly

**Step 1: Delete problematic patch 0010**
```bash
cd /home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches
rm -f 0010-src-api-Make-sockets.c-compatible-with-Musl.patch*
```

**Step 2: Build (source will be extracted)**
```bash
cd /home/gileadcosman/pythonlinux/unikraft-echo-server
kraft build -p qemu -m x86_64
```

**Step 3: When source is extracted, apply fixes**
In another terminal, wait for source to appear, then:
```bash
# Wait for this file to exist:
SOURCE="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c"

# Monitor and fix when ready
while [ ! -f "$SOURCE" ]; do sleep 2; done
sudo bash /home/gileadcosman/pythonlinux/apply_source_fixes_after_extraction.sh
```

**Step 4: Mark patches done and continue**
```bash
touch /home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/liblwip/.patched
# Build should continue automatically, or re-run:
kraft build -p qemu -m x86_64
```

## Automated Approach

Or use the automated script that monitors and fixes:
```bash
/home/gileadcosman/pythonlinux/build_and_fix.sh
```

This will:
1. Start the build
2. Wait for source extraction
3. Apply fixes automatically
4. Continue build

## Why This Works

- Patches are applied AFTER source extraction
- Even if patches fail, source is already extracted
- We can modify source directly and mark patches as done
- Build continues with our modifications

This is cleaner than fighting with patch line numbers!
