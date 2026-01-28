#!/usr/bin/env python3
"""
MiniKraft Build System - Python-based build system for minimal unikernel
"""

import os
import sys
import subprocess
import shutil
import argparse
from pathlib import Path

DEFS = [
    "-Dasm=__asm__",
]

# Default to bare metal mode (no virtio) unless explicitly enabled
BARE_METAL_DEFS = [
    "-Dasm=__asm__",
    "-DBARE_METAL=1",  # Disable virtio/networking for bare metal
]

class MiniKraftBuilder:
    def __init__(self, source_dir="src", build_dir="build", arch="x86_64", network_type="user", bare_metal=False, qemu_path=None, echo=False, enable_logging=False):
        self.source_dir = Path(source_dir)
        self.build_dir = Path(build_dir)
        self.arch = arch
        self.network_type = network_type  # "user" or "tap"
        self.bare_metal = bare_metal  # If True, disable virtio/networking
        self.echo = echo  # If True, run echo server test instead of Hello World
        self.enable_logging = enable_logging  # If True, enable logging via ENABLE_LOGGING define
        self.toolchain_prefix = self._detect_toolchain()
        self.qemu_path = self._detect_qemu(qemu_path)
        self.display_backend = self._detect_display_backend()
        self.network_backends = self._detect_network_backends()
        
    def _detect_toolchain(self):
        """Detect available toolchain"""
        # Try common toolchain prefixes
        prefixes = ["x86_64-linux-gnu-", "x86_64-elf-", ""]
        for prefix in prefixes:
            if shutil.which(f"{prefix}gcc"):
                return prefix
        raise RuntimeError("No suitable GCC toolchain found. Install gcc or x86_64-elf-gcc")
    
    def _detect_qemu(self, qemu_path=None):
        """Detect QEMU binary path"""
        if qemu_path:
            qemu_path = Path(qemu_path)
            if qemu_path.exists() and qemu_path.is_file():
                return str(qemu_path)
            else:
                raise RuntimeError(f"Specified QEMU path does not exist: {qemu_path}")
        
        # Try custom QEMU in ../qemu/build/qemu-system-x86_64 (relative to minikraft/)
        project_root = Path(__file__).parent.parent
        custom_qemu = project_root / "qemu" / "build" / "qemu-system-x86_64"
        if custom_qemu.exists():
            print(f"Found custom QEMU at: {custom_qemu}")
            return str(custom_qemu)
        
        # Fall back to system QEMU
        system_qemu = shutil.which("qemu-system-x86_64")
        if system_qemu:
            print(f"Using system QEMU: {system_qemu}")
            return system_qemu
        
        raise RuntimeError("No QEMU binary found. Either build QEMU or install qemu-system-x86_64")
    
    def _detect_display_backend(self):
        """Detect available display backends in QEMU"""
        try:
            result = subprocess.run(
                [self.qemu_path, "-display", "help"],
                capture_output=True,
                text=True,
                check=False
            )
            output = result.stdout + result.stderr
            
            # Check for available backends in order of preference
            backends = ["gtk", "sdl", "curses", "vnc"]
            for backend in backends:
                if backend in output.lower():
                    return backend
            
            # Default to curses if nothing else is available
            return "curses"
        except:
            # If detection fails, default to SDL
            return "sdl"
    
    def _detect_network_backends(self):
        """Detect available network backends in QEMU"""
        try:
            result = subprocess.run(
                [self.qemu_path, "-netdev", "help"],
                capture_output=True,
                text=True,
                check=False
            )
            output = result.stdout + result.stderr
            
            available = []
            backends_to_check = ["user", "tap", "socket", "stream", "dgram", "bridge"]
            for backend in backends_to_check:
                if backend in output.lower():
                    available.append(backend)
            
            if available:
                print(f"Available network backends: {', '.join(available)}")
            else:
                print("Warning: No common network backends detected")
            
            return available
        except:
            # If detection fails, return empty list
            print("Warning: Could not detect network backends")
            return []
    
    def _run_command(self, cmd, check=True, ignore_warnings=False):
        """Run a shell command
        
        Args:
            check: If True, raise exception on non-zero exit code
            ignore_warnings: If True, don't fail on warnings (only real errors)
        """
        print(f"Running: {' '.join(cmd)}")
        result = subprocess.run(cmd, check=False, capture_output=True, text=True)
        
        # Print output
        if result.stdout:
            print(result.stdout, end='')
        if result.stderr:
            print(result.stderr, end='', file=sys.stderr)
        
        # If ignore_warnings is True, check for real errors vs warnings
        if ignore_warnings and result.returncode != 0:
            combined = (result.stderr + result.stdout).lower()
            
            # Check for warnings (which are OK)
            has_warning = any(kw in combined for kw in [
                'warning:', 'warning ', 'warning:', 'warning[', 'warning(',
                '[-w', '[-warn', 'unused', 'implicit', 'deprecated',
                'note:', 'note ', 'suggest', 'maybe-uninitialized',
                'comparison', 'sign-compare', 'uninitialized', 'format='
            ])
            
            # Check for actual errors (not warnings)
            has_error = any(kw in combined for kw in [
                'fatal error:', 'error:', 'cannot open', 'permission denied', 
                'no such file', 'undefined reference', 'undefined symbol',
                'collect2: error', 'ld: error', 'multiple definition of',
                'undefined reference to', 'cannot find -l', 'no input files',
                'failed to build', 'build failed'
            ])
            
            # If there are warnings but no errors, continue (warnings are OK)
            if has_warning and not has_error:
                # Warnings are OK - continue
                return result
            elif has_error:
                # Real error - fail
                if check:
                    raise subprocess.CalledProcessError(result.returncode, cmd, result.stdout, result.stderr)
                return result
            # else: unknown non-zero exit, be safe and continue if check=False
        
        # Normal check behavior
        if check and result.returncode != 0:
            raise subprocess.CalledProcessError(result.returncode, cmd, result.stdout, result.stderr)
        
        return result
    
    def clean(self):
        """Clean build directory"""
        if self.build_dir.exists():
            print(f"Cleaning {self.build_dir}...")
            shutil.rmtree(self.build_dir)
        self.build_dir.mkdir(parents=True, exist_ok=True)
    
    def build(self):
        """Build the unikernel"""
        print("=" * 50)
        print("Building MiniKraft Unikernel")
        print("=" * 50)
        
        # Create build directory
        self.build_dir.mkdir(parents=True, exist_ok=True)
        
        # Collect all source files
        c_files = list(self.source_dir.rglob("*.c"))
        # Exclude virtio_stub.c since virtio_bus.c has the real implementations
        c_files = [f for f in c_files if not f.name.endswith("virtio_stub.c")]
        s_files = list(self.source_dir.rglob("*.S"))
        
        print(f"Found {len(c_files)} C files and {len(s_files)} assembly files")
        
        # Compile C files
        objects = []
        for c_file in c_files:
            obj_file = self.build_dir / f"{c_file.stem}.o"
            objects.append(obj_file)
            
            # Use bare metal defines if building for bare metal
            defs = BARE_METAL_DEFS if self.bare_metal else DEFS
            
            # Add echo server define if --echo flag is set
            if self.echo:
                defs = defs + ["-DRUN_ECHO_SERVER=1"]
            
            # Add logging define if --enable-logging flag is set
            if self.enable_logging:
                defs = defs + ["-DENABLE_LOGGING"]
            
            cmd = [
                f"{self.toolchain_prefix}gcc",
                '-Ofast',
                "-m32",
                "-ffreestanding",
                "-fno-stack-protector",
                "-fno-pic",
                "-mno-red-zone",
                "-Wall",
                "-Wextra",
                "-std=c11",
                "-I", str(self.source_dir / "include"),
                "-c",
                str(c_file),
                "-o",
                str(obj_file)
            ] + defs
            # Ignore warnings during compilation - they shouldn't stop the build
            result = self._run_command(cmd, ignore_warnings=True)
            # Verify object file was created (even with warnings, gcc should produce the .o file)
            if not obj_file.exists():
                raise RuntimeError(f"Compilation failed: {c_file} did not produce {obj_file}")
        
        # Compile assembly files
        for s_file in s_files:
            obj_file = self.build_dir / f"{s_file.stem}.o"
            objects.append(obj_file)
            
            cmd = [
                f"{self.toolchain_prefix}gcc",
                '-Ofast',
                "-m32",
                "-ffreestanding",
                "-fno-stack-protector",
                "-fno-pic",
                "-c",
                str(s_file),
                "-o",
                str(obj_file)
            ] + DEFS
            # Ignore warnings during compilation - they shouldn't stop the build
            result = self._run_command(cmd, ignore_warnings=True)
            # Verify object file was created (even with warnings, gcc should produce the .o file)
            if not obj_file.exists():
                raise RuntimeError(f"Assembly compilation failed: {s_file} did not produce {obj_file}")
        
        # Link
        kernel_bin = self.build_dir / "kernel.bin"
        linker_script = self.source_dir / "kernel" / "linker.ld"
        
        cmd = [
            f"{self.toolchain_prefix}ld",
            "-m", "elf_i386",
            "-T", str(linker_script),
            "-o", str(kernel_bin),
            *[str(obj) for obj in objects]
        ]
        # Linker errors are real errors, so check=True (default) and ignore_warnings=False (default)
        self._run_command(cmd)
        
        # Verify kernel binary was created
        if not kernel_bin.exists():
            raise RuntimeError(f"Linking failed: {kernel_bin} was not created")
        
        # Create simple kernel image (multiboot format)
        img_path = self.build_dir / "minikraft.img"
        self._create_kernel_image(kernel_bin, img_path)
        
        # Verify image was created and is valid (not empty)
        if not img_path.exists():
            raise RuntimeError(f"Kernel image creation failed: {img_path} was not created")
        
        img_size = img_path.stat().st_size
        if img_size == 0:
            raise RuntimeError(f"Kernel image is empty (0 bytes): {img_path}")
        if img_size < 1024:  # Kernel should be at least 1KB
            raise RuntimeError(f"Kernel image is suspiciously small ({img_size} bytes): {img_path}")
        
        print(f"\n✓ Build complete! Kernel image: {img_path} ({img_size} bytes)")
        return img_path
    
    def _create_kernel_image(self, kernel_bin, img_path):
        """Create a simple kernel image file"""
        shutil.copy(kernel_bin, img_path)
        size = Path(img_path).stat().st_size
        print(f"Created kernel image: {img_path} ({size} bytes)")
    
    def run_qemu(self, image_path=None, auto=True, nographic=False, vnc=False):
        """Run the unikernel in QEMU"""
        if image_path is None:
            image_path = self.build_dir / "minikraft.img"
        
        if not Path(image_path).exists():
            print(f"Error: Image not found at {image_path}")
            print("Building first...")
            image_path = self.build()
        
        print("\n" + "=" * 50)
        print("Starting QEMU")
        print("=" * 50)
        
        if nographic:
            print("Using nographic mode (terminal-based)")
            print("Press Ctrl+A then X to exit QEMU\n")
        elif vnc:
            print("Using VNC mode")
            print("Connect with: vncviewer localhost:5900")
            print("Press Ctrl+A then X to exit QEMU\n")
        else:
            print("Using GTK display")
            print("Click on QEMU window to give it keyboard focus")
            print("Press Ctrl+Alt+G to release mouse/keyboard from QEMU")
            print("Press Ctrl+A then X to exit QEMU\n")
        
        # Check for KVM
        kvm_args = []
        if Path("/dev/kvm").exists():
            try:
                if os.access("/dev/kvm", os.R_OK | os.W_OK):
                    kvm_args = ["-enable-kvm", "-cpu", "host"]
                    print("KVM acceleration enabled")
            except:
                pass
        
        if not kvm_args:
            print("KVM not available, using TCG (slower)")
        
        # QEMU command - boot multiboot kernel with BIOS
        # Try to find BIOS path, but it's optional (QEMU has defaults)
        bios_args = []
        bios_paths = [
            "/usr/share/qemu/bios-256k.bin",
            "/usr/share/seabios/bios.bin",
            "/usr/share/qemu/seabios.bin"
        ]
        for bios_path in bios_paths:
            if Path(bios_path).exists():
                bios_args = ["-bios", bios_path]
                break
        
        cmd = [
            self.qemu_path,
            *kvm_args,
            *bios_args,  # Include BIOS if found
            "-kernel", str(image_path),  # Boot multiboot kernel directly
            "-m", "64M",
        ]
        
        # Configure display based on mode
        if nographic:
            # Nographic mode: all I/O through terminal
            # Use multiplexed stdio for both serial and monitor
            cmd.extend([
                "-nographic",
                "-chardev", "stdio,id=serial0,mux=on,signal=off",
                "-serial", "chardev:serial0",
                "-monitor", "chardev:serial0",
            ])
            print("Note: In nographic mode, use Ctrl+A H for help")
            print("      Ctrl+A X to exit, Ctrl+A C to switch to monitor")
        elif vnc:
            # VNC mode: connect via VNC viewer
            if "vnc" in self.display_backend:
                cmd.extend([
                    "-vga", "std",
                    "-display", "vnc=:0",  # VNC on port 5900
                ])
            else:
                print("Warning: VNC not available, falling back to SDL")
                cmd.extend([
                    "-vga", "std",
                    "-display", "sdl",
                ])
            # Serial console for output
            cmd.extend([
                "-chardev", "stdio,id=serial0",
                "-serial", "chardev:serial0",
            ])
            # Monitor on separate channel
            cmd.extend([
                "-monitor", "stdio",
            ])
        else:
            # GUI mode: Try GTK first, then SDL, then curses
            if self.display_backend == "gtk":
                # GTK mode: GUI window
                cmd.extend([
                    "-vga", "std",
                    "-display", "gtk,zoom-to-fit=off,grab-on-hover=on",
                ])
                print("Using GTK display backend")
            elif self.display_backend == "sdl":
                # SDL mode: GUI window
                cmd.extend([
                    "-vga", "std",
                    "-display", "sdl",
                ])
                print("Using SDL display backend")
            elif self.display_backend == "curses":
                # Curses mode: text-based GUI
                cmd.extend([
                    "-vga", "std",
                    "-display", "curses",
                ])
                print("Using curses display backend")
            else:
                # Fallback: use SDL
                cmd.extend([
                    "-vga", "std",
                    "-display", "sdl",
                ])
                print(f"Using {self.display_backend} display backend (auto-detected)")
            
            # Serial console for output
            cmd.extend([
                "-chardev", "stdio,id=serial0",
                "-serial", "chardev:serial0",
            ])
            # Monitor on separate channel (but won't work well with GUI, so use telnet or unix socket)
            # For simplicity, disable monitor in GUI mode or use telnet
            cmd.extend([
                "-monitor", "none",  # Disable monitor in GUI mode to avoid conflicts
            ])
        
        # Configure networking based on type and available backends
        if self.bare_metal:
            # Bare metal mode: no networking
            print("Bare metal mode: networking disabled")
        elif self.network_type == "tap":
            # TAP networking (requires root and setup)
            if "tap" not in self.network_backends:
                print("Warning: TAP networking not available in this QEMU build")
                print(f"Available network backends: {', '.join(self.network_backends)}")
                print("Networking disabled")
            else:
                tap_name = os.environ.get("TAP_NAME", "tap0")
                print(f"Using TAP networking with interface: {tap_name}")
                print("Note: TAP interface must be set up first (see setup_tap.sh)")
                cmd.extend([
                    "-netdev", f"tap,id=mynet0,ifname={tap_name},script=no,downscript=no",
                    "-device", "virtio-net-pci,netdev=mynet0"
                ])
        else:
            # Try user-mode networking first, fall back to tap if not available
            if "user" in self.network_backends:
                # User-mode networking (default)
                # Forward UDP and TCP port 8081 from host to guest port 8080 for echo server testing
                # Note: Using 8081 on host to avoid conflicts with other services
                # The guest listens on port 8080 (ECHO_PORT), host connects via 8081
                print("Using user-mode networking (UDP forwarding may be unreliable)")
                cmd.extend([
                    "-netdev", "user,id=mynet0,hostfwd=udp::8081-:8080,hostfwd=tcp::8081-:8080",
                    "-device", "virtio-net-pci,netdev=mynet0"
                ])
            elif "tap" in self.network_backends:
                # Fall back to TAP if user mode not available
                print("Warning: User-mode networking not available in this QEMU build")
                print("Falling back to TAP networking (requires root and setup)")
                tap_name = os.environ.get("TAP_NAME", "tap0")
                print(f"Using TAP networking with interface: {tap_name}")
                print("Note: TAP interface must be set up first. Run with --network=tap and set up TAP interface")
                cmd.extend([
                    "-netdev", f"tap,id=mynet0,ifname={tap_name},script=no,downscript=no",
                    "-device", "virtio-net-pci,netdev=mynet0"
                ])
            else:
                # No suitable network backend available
                print("Warning: No suitable network backend available in this QEMU build")
                print(f"Available network backends: {', '.join(self.network_backends) if self.network_backends else 'none'}")
                print("Networking disabled. To enable networking, rebuild QEMU with user or tap support.")
        cmd.extend(['-d', 'net'])
        if auto:
            print("Auto-running QEMU...")
            print(" ".join(cmd))
            try:
                subprocess.run(cmd, check=False)
            except KeyboardInterrupt:
                print("\nQEMU interrupted")
        else:
            print("To run QEMU manually:")
            print(" ".join(cmd))
            return cmd

def main():
    parser = argparse.ArgumentParser(description="MiniKraft Build System")
    parser.add_argument("command", choices=["build", "clean", "run", "all"], 
                       default="all", nargs="?",
                       help="Command to run (default: all)")
    parser.add_argument("--source-dir", default="src", help="Source directory")
    parser.add_argument("--build-dir", default="build", help="Build directory")
    parser.add_argument("--arch", default="x86_64", help="Target architecture")
    parser.add_argument("--network", choices=["user", "tap"], default="user",
                       help="Network type: 'user' (user-mode, default) or 'tap' (TAP interface, requires root)")
    parser.add_argument("--bare-metal", action="store_true",
                       help="Build for bare metal (disable virtio/networking - use for USB boot on real hardware)")
    parser.add_argument("--no-auto-run", action="store_true", 
                       help="Don't auto-run QEMU, just print command")
    parser.add_argument("--nographic", action="store_true",
                       help="Run QEMU in nographic mode (terminal-based, no GUI)")
    parser.add_argument("--vnc", action="store_true",
                       help="Run QEMU with VNC display (connect with vncviewer localhost:5900)")
    parser.add_argument("--qemu-path", default=None,
                       help="Path to custom QEMU binary (default: auto-detect ../qemu/build/qemu-system-x86_64 or system QEMU)")
    parser.add_argument("--echo", action="store_true",
                       help="Run echo server test instead of Hello World test")
    parser.add_argument("--enable-logging", action="store_true",
                       help="Enable logging in minikraft (adds -DENABLE_LOGGING compiler flag)")
    
    args = parser.parse_args()
    
    builder = MiniKraftBuilder(
        source_dir=args.source_dir,
        build_dir=args.build_dir,
        arch=args.arch,
        network_type=args.network,
        bare_metal=args.bare_metal,
        qemu_path=args.qemu_path,
        echo=args.echo,
        enable_logging=args.enable_logging
    )
    
    try:
        if args.command == "clean":
            builder.clean()
        elif args.command == "build":
            builder.build()
        elif args.command == "run":
            builder.run_qemu(auto=not args.no_auto_run, 
                            nographic=args.nographic,
                            vnc=args.vnc)
        elif args.command == "all":
            builder.clean()
            image = builder.build()
            builder.run_qemu(image, auto=not args.no_auto_run,
                            nographic=args.nographic,
                            vnc=args.vnc)
    except KeyboardInterrupt:
        print("\nBuild interrupted")
        sys.exit(1)
    except Exception as e:
        print(f"Error: {e}", file=sys.stderr)
        sys.exit(1)

if __name__ == "__main__":
    main()

