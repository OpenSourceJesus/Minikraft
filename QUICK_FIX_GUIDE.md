# Quick Fix Guide - Source Not Extracted Yet

## The Problem
The `modify_source_directly.sh` script needs source files to be extracted first, but the build fails at the patch stage before you can modify them.

## Solution: Let Build Extract Source, Then Modify

**Step 1: Skip problematic patches (already done)**
```bash
cd /home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/patches
# Patches 0001, 0002, 0010 should already be skipped (.skip extension)
```

**Step 2: Run build - it will extract source before patches fail**
```bash
cd /home/gileadcosman/pythonlinux/unikraft-echo-server
make 2>&1 | tee /tmp/build.log
```

Watch for messages like:
- `FETCH liblwip: ...`
- `UNTAR liblwip: ...`  
- `UNZIP liblwip: ...`

**Step 3: In another terminal, wait for source to appear, then modify**
```bash
# Wait for this file to exist:
SOURCE_FILE="/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/api/sockets.c"

# Monitor for file
while [ ! -f "$SOURCE_FILE" ]; do
    echo "Waiting for source extraction..."
    sleep 2
done

echo "✓ Source extracted! Modifying now..."
sudo bash /home/gileadcosman/pythonlinux/modify_source_directly.sh
```

**Step 4: Continue build**
Once source is modified, the build should continue. If it stopped, you may need to:
- Touch the `.patched` file to skip patch stage: `touch .unikraft/build/liblwip/.patched`
- Or just re-run `make` (it should skip already-extracted source)

## Alternative: Manual Extraction (if build won't start)

If the build won't even start extraction:

1. Find the lwip archive/zip
2. Manually extract it to `.unikraft/build/liblwip/origin/`
3. Modify source
4. Touch `.unikraft/build/liblwip/.origin` to mark as extracted
5. Continue build

## Simplest Approach

Just run:
```bash
cd /home/gileadcosman/pythonlinux/unikraft-echo-server
make
```

Even if patches fail, **source is extracted before patches are applied**. So:
1. Build runs → extracts source → tries patches → patches fail
2. Source is now in `.unikraft/build/liblwip/origin/.../src/api/sockets.c`
3. Modify that file
4. Touch `.unikraft/build/liblwip/.patched` to skip patches
5. Re-run make (or let it continue if it didn't exit)

The source **will be there** even if patches fail!
