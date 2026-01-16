# Final Build Command - Correct Format

## The Issue
`kraft build --target qemu-x86_64` doesn't work. Use `--plat` and `--arch` instead.

## Correct Command

```bash
cd /home/gileadcosman/pythonlinux/unikraft-echo-server
kraft build --plat qemu --arch x86_64
```

Or shorter:
```bash
kraft build -p qemu -m x86_64
```

## What This Does

1. Extracts source automatically (to `.unikraft/build/liblwip/origin/...`)
2. Applies patches (may fail, but source is already extracted)
3. Builds the application

## If Patches Fail

**Source is already extracted before patches are applied!**

1. Check source is there:
   ```bash
   ls -la .unikraft/build/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c
   ```

2. Modify source:
   ```bash
   sudo bash /home/gileadcosman/pythonlinux/modify_source_directly.sh
   ```

3. Mark patches done:
   ```bash
   touch .unikraft/build/liblwip/.patched
   ```

4. Continue build:
   ```bash
   kraft build -p qemu -m x86_64
   ```

## Automated Script

The updated script uses the correct format:
```bash
/home/gileadcosman/pythonlinux/build_and_fix.sh
```

## Summary

- ❌ Wrong: `kraft build --target qemu-x86_64`
- ✅ Right: `kraft build --plat qemu --arch x86_64`
- ✅ Also right: `kraft build -p qemu -m x86_64`
