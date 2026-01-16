# Simple Solution - Build with kraft

## The Issue
`make` says "No targets" because the Makefile needs the Unikraft build system to be properly set up. Since you have a `Kraftfile`, use `kraft` instead.

## Simple Solution

**Just run:**
```bash
cd /home/gileadcosman/pythonlinux/unikraft-echo-server
kraft build --target qemu-x86_64 --yes
```

This will:
1. Extract source automatically
2. Try to apply patches (they may fail, but source is already extracted)
3. Build the application

**If patches fail during build:**
1. Source is already extracted at: `.unikraft/build/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c`
2. Modify source: `sudo bash /home/gileadcosman/pythonlinux/modify_source_directly.sh`
3. Mark patches done: `touch .unikraft/build/liblwip/.patched`
4. Re-run: `kraft build --target qemu-x86_64 --yes`

## Automated Solution

Or use the automated script:
```bash
/home/gileadcosman/pythonlinux/build_and_fix.sh
```

This script will:
- Start the build
- Wait for source extraction
- Modify source automatically
- Continue the build

## Why kraft instead of make?

Unikraft apps can be built with either:
- **kraft** (newer, easier) - uses Kraftfile
- **make** (traditional) - requires UK_ROOT and Unikraft build system properly set up

Since you have a Kraftfile, `kraft build` is the recommended approach.
