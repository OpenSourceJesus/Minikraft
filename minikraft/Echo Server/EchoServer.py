import subprocess
import os
import sys
import glob
import shutil
import tempfile

def run_command(command, description):
    """Utility to run system commands and handle errors."""
    print(f"--- {description} ---")
    try:
        result = subprocess.run(command, check=True, capture_output=True, text=True)
        return result.stdout
    except subprocess.CalledProcessError as e:
        print(f"Error during {description}: {e.stderr}")
        sys.exit(1)

def create_init_binary(initramfs_dir, server_bin_name):
    """Create a minimal C-based init program that runs the server."""
    init_c = os.path.join(initramfs_dir, "init.c")
    
    # Write a simple C program that execs the server
    with open(init_c, 'w') as f:
        f.write("""#include <unistd.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>

int main(void) {
    // Open stdout/stderr for messages
    int fd = open("/dev/console", O_WRONLY, 0);
    if (fd >= 0) {
        dup2(fd, 1);  // stdout
        dup2(fd, 2);  // stderr
        close(fd);
    }
    
    printf("=== Echo Server Init Starting ===\\n");
    fflush(stdout);
    
    // Mount essential filesystems (ignore errors if already mounted)
    printf("Mounting /proc...\\n");
    fflush(stdout);
    mount("proc", "/proc", "proc", 0, NULL);
    
    printf("Mounting /sys...\\n");
    fflush(stdout);
    mount("sysfs", "/sys", "sysfs", 0, NULL);
    
    printf("Mounting /tmp...\\n");
    fflush(stdout);
    mount("tmpfs", "/tmp", "tmpfs", 0, NULL);
    
    // Create /dev/null if it doesn't exist
    printf("Setting up /dev/null...\\n");
    fflush(stdout);
    mknod("/dev/null", S_IFCHR | 0666, (1 << 8) | 3);
    
    // Change to root directory
    printf("Changing to root directory...\\n");
    fflush(stdout);
    chdir("/");
    
    // Check if server_bin exists
    printf("Checking for /server_bin...\\n");
    fflush(stdout);
    if (access("/server_bin", F_OK) != 0) {
        printf("ERROR: /server_bin not found!\\n");
        printf("Error: %s\\n", strerror(errno));
        fflush(stdout);
        while(1) sleep(1);  // Hang so we can see the error
    }
    
    printf("Starting echo server...\\n");
    fflush(stdout);
    
    // Execute the server (this replaces the current process)
    char *argv[] = { "/server_bin", NULL };
    char *envp[] = { NULL };
    execve("/server_bin", argv, envp);
    
    // Should never reach here - if we do, execve failed
    printf("ERROR: execve failed!\\n");
    printf("Error: %s\\n", strerror(errno));
    fflush(stdout);
    while(1) sleep(1);  // Hang so we can see the error
    
    return 1;
}
""")
    
    # Compile the init program statically
    init_binary = os.path.join(initramfs_dir, "init")
    try:
        subprocess.run([
            "gcc", "-static", "-o", init_binary, init_c, "-O2"
        ], check=True, capture_output=True)
        os.chmod(init_binary, 0o755)
        os.remove(init_c)  # Clean up source
        return True
    except (subprocess.CalledProcessError, FileNotFoundError) as e:
        # Fall back to shell script if gcc fails
        print("   Warning: Could not compile C init, using shell script instead")
        return False

def create_initramfs(server_bin_path, guest_port):
    """Create an initramfs that automatically runs the echo server."""
    print("--- Creating initramfs with auto-start server ---")
    
    # Create temporary directory for initramfs
    initramfs_dir = tempfile.mkdtemp(prefix="echo_server_initramfs_")
    
    try:
        # Create necessary directories
        os.makedirs(os.path.join(initramfs_dir, "bin"), exist_ok=True)
        os.makedirs(os.path.join(initramfs_dir, "dev"), exist_ok=True)
        os.makedirs(os.path.join(initramfs_dir, "proc"), exist_ok=True)
        os.makedirs(os.path.join(initramfs_dir, "sys"), exist_ok=True)
        os.makedirs(os.path.join(initramfs_dir, "tmp"), exist_ok=True)
        
        # Copy server binary
        server_dest = os.path.join(initramfs_dir, "server_bin")
        shutil.copy2(server_bin_path, server_dest)
        os.chmod(server_dest, 0o755)
        
        # Try to create C-based init (more reliable, no shell needed)
        use_shell_init = not create_init_binary(initramfs_dir, "server_bin")
        
        # If C init failed, create shell script instead
        if use_shell_init:
            init_script = os.path.join(initramfs_dir, "init")
            with open(init_script, 'w') as f:
                f.write(f"""#!/bin/sh
# Mount essential filesystems
mount -t proc proc /proc 2>/dev/null
mount -t sysfs sysfs /sys 2>/dev/null
mount -t tmpfs tmpfs /tmp 2>/dev/null

# Create console device if needed
if [ ! -e /dev/console ]; then
    mknod /dev/console c 5 1 2>/dev/null || true
fi
if [ ! -e /dev/null ]; then
    mknod /dev/null c 1 3 2>/dev/null || true
fi

# Run the echo server (this will run forever)
cd /
exec ./server_bin
""")
            os.chmod(init_script, 0o755)
        
        # Create the initramfs cpio archive
        initramfs_path = os.path.join(os.path.dirname(server_bin_path), "initramfs.cpio.gz")
        print(f"--- Packaging initramfs: {initramfs_path} ---")
        
        # Use find and cpio to create the archive
        find_cmd = ["find", ".", "-print0"]
        cpio_cmd = ["cpio", "-0", "-o", "-H", "newc"]
        
        process1 = subprocess.Popen(find_cmd, cwd=initramfs_dir, stdout=subprocess.PIPE)
        process2 = subprocess.Popen(cpio_cmd, cwd=initramfs_dir, stdin=process1.stdout, stdout=subprocess.PIPE)
        process1.stdout.close()
        
        with open(initramfs_path, 'wb') as outfile:
            gzip_cmd = ["gzip", "-9"]
            process3 = subprocess.Popen(gzip_cmd, stdin=process2.stdout, stdout=outfile)
            process2.stdout.close()
            
            process3.wait()
            if process3.returncode != 0:
                raise subprocess.CalledProcessError(process3.returncode, gzip_cmd)
        
        process2.wait()
        if process2.returncode != 0:
            raise subprocess.CalledProcessError(process2.returncode, cpio_cmd)
        
        process1.wait()
        if process1.returncode != 0:
            raise subprocess.CalledProcessError(process1.returncode, find_cmd)
        
        print(f"✓ Initramfs created: {initramfs_path}")
        return initramfs_path
        
    finally:
        # Cleanup temporary directory
        shutil.rmtree(initramfs_dir, ignore_errors=True)

def find_kernel_assets():
    """Attempts to find a local kernel and initrd to boot QEMU without a disk."""
    kernels = glob.glob("/boot/vmlinuz*")
    initrds = glob.glob("/boot/initrd.img*")
    
    # Filter out inaccessible files and prefer non-.old kernels
    accessible_kernels = []
    for kernel in kernels:
        # Skip .old kernels and check if file is readable
        if ".old" in kernel:
            continue
        if os.access(kernel, os.R_OK):
            accessible_kernels.append(kernel)
    
    accessible_initrds = []
    for initrd in initrds:
        # Skip .old initrds and check if file is readable
        if ".old" in initrd:
            continue
        if os.access(initrd, os.R_OK):
            accessible_initrds.append(initrd)
    
    # Kernel is required, initrd is optional (commented out in QEMU command anyway)
    if not accessible_kernels:
        print(f"Debug: Found {len(kernels)} kernel(s) in /boot/, but none are readable.")
        print(f"Debug: Kernel files found: {kernels}")
        print(f"Debug: Accessible kernels: {accessible_kernels}")
        print("\nHint: You may need to run this script with sudo, or")
        print("      provide a kernel path manually (see line 58 in script).")
        return None, None
    
    # Return the latest version found (alphabetically sorted)
    kernel = sorted(accessible_kernels)[-1]
    initrd = sorted(accessible_initrds)[-1] if accessible_initrds else None
    
    return kernel, initrd

def main():
    # Note: The filenames are swapped - echo_client.c contains the SERVER code
    server_source = "echo_client.c"  # This file actually contains the server code
    client_source = "echo_server.c"  # This file actually contains the client code
    server_bin = "./server_bin"
    client_bin = "./client_bin"

    # 1. Compile binaries
    if not os.path.exists(server_source):
        print(f"Error: {server_source} not found!")
        sys.exit(1)
    
    # Always recompile to ensure we're using the correct source
    # (The source files were previously swapped, so old binaries might be wrong)
    if os.path.exists(server_bin):
        print(f"--- Removing old server binary: {server_bin} ---")
        os.remove(server_bin)
    
    run_command(["gcc", "-static", server_source, "-o", server_bin], "Compiling Server (Static)")
    
    if os.path.exists(client_source):
        if not os.path.exists(client_bin):
            run_command(["gcc", client_source, "-o", client_bin], "Compiling Client")
        else:
            print(f"--- Client binary already exists: {client_bin} ---")

    # 2. Create initramfs with auto-start server
    host_port = "12345"
    guest_port = "8080"
    
    initramfs = create_initramfs(server_bin, guest_port)

    # 3. Setup QEMU Direct Boot
    # kernel, initrd = find_kernel_assets()
    # Alternative: use a custom kernel path
    kernel = '../minikraft/build/minikraft.img'
    
    if not os.path.exists(kernel):
        print(f"\nError: Kernel not found at: {kernel}")
        print("Options:")
        print("  1. Check the kernel path is correct")
        print("  2. Build minikraft first")
        print("  3. Use a different kernel by modifying line 68 in EchoServer.py")
        sys.exit(1)

    # Build the QEMU command using Direct Kernel Boot (-kernel and -initrd)
    # Use modern QEMU networking syntax with virtio-net
    qemu_cmd = [
        "qemu-system-x86_64",
        "-kernel", kernel,
        "-initrd", initramfs,
        "-append", "console=ttyS0", # Direct output to serial/terminal
        "-serial", "stdio",          # Capture serial output
        # "-nographic",               # No GUI window (uncomment for headless)
        "-m", "512M",
        "-netdev", f"user,id=net0,hostfwd=tcp::{host_port}-:{guest_port},hostfwd=udp::{host_port}-:{guest_port}",
        "-device", "virtio-net-pci,netdev=net0"
    ]

    print(f"\n[BOOT CONFIGURATION]")
    print(f"Kernel: {kernel}")
    print(f"Initramfs: {initramfs}")
    print(f"Forwarding: Host {host_port} -> Guest {guest_port}")
    print(f"\nThe echo server will start automatically on boot!")
    print(f"Test it with: echo 'Hello' | nc 127.0.0.1 {host_port}\n")

    print("--- Starting QEMU ---")
    print("(Press Ctrl+C to stop QEMU)")
    print("")

    subprocess.check_call(qemu_cmd)

if __name__ == "__main__":
    main()