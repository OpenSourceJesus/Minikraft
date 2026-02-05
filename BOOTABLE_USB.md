# Creating a Bootable USB for MiniKraft

## ⚠️ WARNING ⚠️

**Booting MiniKraft on physical hardware is EXPERIMENTAL and POTENTIALLY DANGEROUS.**

- This is educational/experimental code, not production-ready
- Could crash or hang your system
- May not work on many systems due to hardware differences
- Could potentially damage hardware or corrupt data (though unlikely)
- **USE AT YOUR OWN RISK - Only test on dedicated test hardware!**

## Why Direct USB Flashing Doesn't Work

The `minikraft.img` file is a **raw multiboot kernel binary**, not a bootable disk image. When you flash it directly to USB with Popsicle (or `dd`), the BIOS can't boot it because:

1. **No bootloader**: BIOS needs a bootloader (like GRUB) to load the kernel
2. **No partition table**: The USB needs an MBR or GPT partition table
3. **No filesystem**: The bootloader needs a filesystem to find the kernel
4. **No boot sector**: BIOS looks for boot code at the start of the disk

## Creating a Proper Bootable USB Image

The `create_bootable_usb.sh` script creates a proper bootable USB image with GRUB.

### Requirements

```bash
sudo apt-get install grub-efi-amd64-bin parted dosfstools
```

**Note:** This creates a **UEFI bootable** image (not legacy BIOS). Your system must boot in UEFI mode.

### Steps

1. **Build MiniKraft first:**
   ```bash
   cd minikraft
   python3 build.py build
   ```

2. **Create the bootable USB image:**
   ```bash
   ./create_bootable_usb.sh
   ```

   This creates `build/minikraft_usb.img` with:
   - MBR partition table
   - FAT32 filesystem
   - GRUB bootloader
   - MiniKraft kernel configured

3. **Write to USB drive (CAREFUL!):**
   ```bash
   # First, find your USB device
   lsblk
   # or
   sudo fdisk -l
   
   # Then write (replace /dev/sdX with your USB device, e.g., /dev/sdb)
   # WARNING: This will ERASE everything on the USB drive!
   sudo dd if=build/minikraft_usb.img of=/dev/sdX bs=4M status=progress oflag=sync
   ```

4. **Boot from USB:**
   - Reboot and enter BIOS/UEFI setup
   - Set USB as first boot device
   - Save and exit

## Alternative: Use QEMU (Recommended)

Instead of booting on physical hardware, use QEMU which is safer:

```bash
python3 build.py
```

This automatically builds and runs MiniKraft in QEMU.

## Troubleshooting

**USB not showing in BIOS/UEFI:**
- **Ensure UEFI mode is enabled** - This image uses UEFI boot. Make sure your system is in UEFI mode (not Legacy/CSM mode):
  1. Enter BIOS/UEFI setup (usually F2, F12, Del, or Esc during boot)
  2. Look for "Boot Mode" or "UEFI/Legacy Boot"
  3. Ensure UEFI mode is enabled (not Legacy/CSM)
  4. Some systems may have "Secure Boot" - you may need to disable it for custom kernels
  5. Save and exit
  6. Boot again - the USB should appear in the UEFI boot menu

- **Check boot order** - Make sure USB is enabled in boot order and set as first priority

- **Try UEFI Boot Menu** - Press F12, F8, or Esc during boot to access the boot device menu and select your USB drive

- **Try different USB ports** - Some ports may not support boot (especially USB 3.0 ports on older systems). Try USB 2.0 ports.

- **Verify the image was written correctly:**
  ```bash
  # Check partition table
  sudo fdisk -l /dev/sdX  # Replace sdX with your USB device
  # Should show partition marked with * in Boot column
  ```

- **Some BIOSes require specific USB format** - If still not working, the BIOS might not support booting from the USB format we're using

**Kernel doesn't boot:**
- Hardware compatibility issues are likely - MiniKraft is minimal
- Try on different hardware
- Check if QEMU works first: `python3 build.py run`

**Script fails:**
- Make sure you have all dependencies installed
- May need to adjust loop device handling on some systems
- Try running with `sudo` if permissions fail

## What the Script Does

1. Creates a 64MB disk image file
2. Creates a GPT partition table with one EFI System Partition (FAT32)
3. Formats the partition as FAT32
4. Installs GRUB EFI bootloader (x86_64-efi)
5. Configures GRUB to boot the multiboot kernel
6. Copies the MiniKraft kernel to the filesystem

The result is a proper UEFI bootable disk image that UEFI firmware can recognize and boot from.

