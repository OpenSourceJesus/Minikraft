#!/usr/bin/python3
"""
mklinux.py - Build and run Linux kernels and Unikraft applications with QEMU

Unikraft Usage:
  # Setup a new Unikraft application (requires kraft tool)
  python3 mklinux.py --setup-unikraft [--app APP_NAME] [--app-path PATH]
  
  # Build Unikraft application
  python3 mklinux.py --build-unikraft [--app APP_NAME] [--app-path PATH]
  
  # Run Unikraft in QEMU (builds automatically if needed)
  python3 mklinux.py --unikraft [--app APP_NAME] [--app-path PATH] [--memory SIZE] [--nographic] [--no-kvm] [--no-network]
  
  # Examples:
  python3 mklinux.py --unikraft --app helloworld
  python3 mklinux.py --unikraft --app-path ./my-unikraft-app --memory 1G --nographic
  
  # Install kraft tool first:
  # Recommended: curl --proto '=https' --tlsv1.2 -sSf https://get.kraftkit.sh | sh
  # Or for Debian/Ubuntu: Add APT repo and install (see check_kraft_installed() for details)
  # Or download binary from: https://github.com/unikraft/kraftkit/releases/latest

Linux Kernel Usage:
  # Build and run Linux kernel (existing functionality)
  python3 mklinux.py --run [--kvm]
"""

## https://unix.stackexchange.com/questions/684135/why-do-i-have-to-statically-link-a-c-program-if-i-want-to-use-it-as-the-init-pro
## https://github.com/indygreg/python-build-standalone.git
## https://www.reddit.com/r/C_Programming/comments/130rofz/is_it_possible_to_create_a_static_binary_that/
## https://github.com/pfalcon/foreign-dlopen
## https://github.com/marler8997/reloader
## https://stackoverflow.com/questions/24583614/want-to-build-bare-linux-system-that-has-only-a-kernel-and-one-binary
## https://www.reddit.com/r/C_Programming/comments/130rofz/is_it_possible_to_create_a_static_binary_that/

import os, sys, subprocess
import shutil
import signal
import socket
import time
import re

# Path to QEMU executable
# Use --system-qemu flag to use system QEMU instead of custom build
if '--system-qemu' in sys.argv:
	QEMU_BIN = 'qemu-system-x86_64'  # Use system QEMU
else:
	QEMU_BIN = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'qemu-10.2.0', 'build', 'qemu-system-x86_64')


## https://github.com/unikernelLinux/ukl.git
# if not os.path.isdir('ukl'):
# 	cmd = 'git clone --depth 1 https://github.com/unikernelLinux/ukl.git'
# 	print(cmd)
# 	os.system(cmd)
# 	os.system('cd ukl && git submodule update --init --depth 1')
# 	os.system('cd ukl && autoconf -i')
# 	os.system('cd ukl && ./configure --with-program=hello')
# 	os.system('make')
# 	sys.exit()


# PBS = 'python-build-standalone'

# if not os.path.isdir(PBS):
# 	cmd = 'git clone --depth 1 https://github.com/indygreg/python-build-standalone.git'.split()
# 	print(cmd)
# 	subprocess.check_call(cmd)
# 	sys.exit()

## https://stackoverflow.com/questions/46984168/static-linking-python-library-to-c-c-with-numpy
## https://wiki.python.org/moin/BuildStatically

## https://github.com/bendmorris/static-python
## https://github.com/python-cmake-buildsystem/python-cmake-buildsystem
## https://stackoverflow.com/questions/1150373/compile-the-python-interpreter-statically
## ./configure LDFLAGS="-static -static-libgcc" CPPFLAGS="-static"

## https://docs.python.org/3/using/configure.html

build_cpython = False
if not os.path.isdir('cpython'):
	cmd = 'git clone --depth 1 https://github.com/python/cpython.git'.split()
	# print(cmd)
	subprocess.check_call(cmd)
	build_cpython = True

if '--static' in sys.argv:
	libpython = './cpython/libpython3.15.a'
else:
	libpython = './cpython/libpython3.15.so'

if '--build-cpython' in sys.argv or build_cpython or not os.path.isfile(libpython):
	## PY_COERCE_C_LOCALE
	#os.environ['LDFLAGS'] = '-static'   ## this makes a static python, but will cause some modules to fail
	#os.system('cd cpython && ./configure --disable-shared --with-static-libpython --without-c-locale-coercion --disable-test-modules --with-ensurepip=no')
	#os.environ['LINKFORSHARED']=''

	if '--static' in sys.argv:
		os.system('cd cpython && ./configure --with-static-libpython --without-c-locale-coercion --disable-test-modules --with-ensurepip=no')
	else:
		os.system('cd cpython && ./configure --enable-shared --without-static-libpython --without-c-locale-coercion --disable-test-modules --with-ensurepip=no')

	os.system('cd cpython && make')
	os.system('ldd ./cpython/python')
	os.system('cd cpython && sudo make install')
	os.system('rm /usr/local/bin/python3 /usr/local/bin/python3.15')

	#gcc  -fno-strict-overflow -Wsign-compare -DNDEBUG -g -Ofast -Wall    -std=c11 -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wstrict-prototypes -Werror=implicit-function-declaration -fvisio
	#gcc -shared -static -static    Modules/arraymodule.o   -o Modules/array.cpython-313-x86_64-linux-gnu.so
	#/usr/bin/ld: /usr/lib/gcc/x86_64-linux-gnu/13/crtbeginT.o: relocation R_X86_64_32 against hidden symbol `__TMC_END__' can not be used when making a shared object
	#/usr/bin/ld: failed to set dynamic section sizes: bad value
	#collect2: error: ld returned 1 exit status
	#make: *** [Makefile:3249: Modules/array.cpython-313-x86_64-linux-gnu.so] Error 1

	## still produces a valid python exe that is fully static


# libpython = 'cpython/build/lib.linux-x86_64-3.13'
#assert os.path.isdir(libpython)
assert os.path.isfile(libpython)
os.system('ldd ' + libpython)

build_linux = False
if not os.path.isdir('linux'):
	cmd = 'git clone --depth 1 https://github.com/torvalds/linux.git'.split()
	# print(cmd)
	subprocess.check_call(cmd)
	build_linux = True

#cmd = 'git clone --depth 1 https://github.com/jaromaz/yosild.git'.split()
#print(cmd)
#subprocess.check_call(cmd)

#https://gist.github.com/ppoffice/d867d9fba0bc687cb28c4d428baf1aa5

# https://github.com/iyht/linux-kernel-qemu

if '--install' in sys.argv:
	os.system('apt-get install libncurses-dev gawk flex bison openssl libssl-dev dkms libelf-dev libudev-dev libpci-dev libiberty-dev autoconf bc llvm cpio qemu-system-x86 xz-utils -y')

## https://unix.stackexchange.com/questions/762349/what-should-do-to-generate-a-minimal-linux-kernel
## https://github.com/bradfitz/minimal-qemu-linux/blob/master/kernel-config.txt
#CONFIG_BINFMT_ELF=y
#CONFIG_COMPAT_BINFMT_ELF=y
#CONFIG_ELFCORE=y
#CONFIG_INET=y
#CONFIG_MULTIUSER=y
#CONFIG_PRINTK=y
#CONFIG_ELF_CORE=y
#CONFIG_HAVE_KVM=y
#CONFIG_VIRTUALIZATION=y
#CONFIG_HAVE_GENERIC_VDSO=y
#CONFIG_GENERIC_GETTIMEOFDAY=y
#CONFIG_GENERIC_VDSO_TIME_NS=y
#CONFIG_FONT_SUPPORT=y
#CONFIG_FONT_8x16=y
#CONFIG_FONT_AUTOSELECT=y
#CONFIG_GENERIC_ALLOCATOR=y
#CONFIG_INTERVAL_TREE=y
#CONFIG_XARRAY_MULTI=y
#CONFIG_ASSOCIATIVE_ARRAY=y
#CONFIG_HAS_IOMEM=y
#CONFIG_HAS_IOPORT=y
#CONFIG_HAS_IOPORT_MAP=y


def parse_linux_config(cfg):
	p = {}
	for ln in cfg.splitlines():
		ln = ln.strip()
		if ln.startswith('#') or not ln: continue
		if '=' not in ln: continue  # Skip lines without '='
		#key , value = ln.split('=')
		key   = ln[ : ln.index('=') ]
		value = ln[ ln.index('=')+1 : ]
		p[key] = value
	return p

LINUX_MIN_OPTS = '''
CONFIG_BINFMT_ELF
CONFIG_COMPAT_BINFMT_ELF
CONFIG_ELFCORE
CONFIG_PRINTK
CONFIG_ELF_CORE
CONFIG_HAVE_KVM
CONFIG_VIRTUALIZATION
CONFIG_HAVE_GENERIC_VDSO
CONFIG_GENERIC_GETTIMEOFDAY
CONFIG_GENERIC_VDSO_TIME_NS
CONFIG_HAS_DMA
CONFIG_DMA_OPS
CONFIG_BINARY_PRINTF
CONFIG_VGA_CONSOLE
CONFIG_SERIAL_CORE
CONFIG_SERIAL_CORE_CONSOLE
CONFIG_TTY
CONFIG_INPUT_KEYBOARD
CONFIG_64BIT
CONFIG_X86_64
CONFIG_X86
CONFIG_INSTRUCTION_DECODER
CONFIG_MMU
CONFIG_X86_64_SMP
CONFIG_SMP
CONFIG_X86_EXTENDED_PLATFORM
CONFIG_X86_SUPPORTS_MEMORY_FAILURE
CONFIG_SCHED_OMIT_FRAME_POINTER
CONFIG_HYPERVISOR_GUEST
CONFIG_PARAVIRT
CONFIG_X86_TSC
CONFIG_X86_HAVE_PAE
CONFIG_X86_CMPXCHG64
CONFIG_X86_CMOV
CONFIG_CPU_SUP_INTEL
CONFIG_CPU_SUP_AMD
CONFIG_MICROCODE
CONFIG_X86_MSR
CONFIG_X86_CPUID
CONFIG_X86_5LEVEL
CONFIG_X86_DIRECT_GBPAGES
CONFIG_HZ_PERIODIC
CONFIG_HZ_1000
CONFIG_RELOCATABLE
CONFIG_DYNAMIC_MEMORY_LAYOUT
CONFIG_DECOMPRESS_GZIP
CONFIG_HAVE_KERNEL_GZIP
CONFIG_KERNEL_GZIP
CONFIG_SYSVIPC
CONFIG_SYSVIPC_SYSCTL
CONFIG_TICK_ONESHOT
CONFIG_NO_HZ_COMMON
CONFIG_USE_X86_SEG_SUPPORT
CONFIG_EARLY_PRINTK
CONFIG_GENERIC_CPU
CONFIG_NET
CONFIG_INET
CONFIG_NET_CORE
CONFIG_PACKET
CONFIG_UNIX
CONFIG_INET_UDP_DIAG
CONFIG_IP_MULTICAST
CONFIG_VIRTIO
CONFIG_VIRTIO_PCI
CONFIG_VIRTIO_NET
CONFIG_VIRTIO_MENU
CONFIG_PCI
CONFIG_PCI_MSI
CONFIG_PCI_MSI_IRQ_DOMAIN
CONFIG_DEVTMPFS
CONFIG_DEVTMPFS_MOUNT
'''.strip().splitlines()

# CONFIG_X86_AMD_PLATFORM_DEVICE

LINUX_CONFIG = {k:True for k in LINUX_MIN_OPTS}

def min_linux_cfg(cfg):
	for k in cfg:
		v = cfg[k]
		if v not in ('y', 'n'): continue
		if k.startswith( ('CONFIG_LD_','CONFIG_CC_', 'CONFIG_AS_', 'CONFIG_GCC_', 'CONFIG_GCC10_', 'CONFIG_THREAD_' ) ): continue
		if k in LINUX_CONFIG:
			if LINUX_CONFIG[k]:
				cfg[k] = 'y'
			else:
				cfg[k] = 'n'
		elif v == 'y':
			cfg[k] = 'n'

def med_linux_cfg(cfg):
	for k in cfg:
		v = cfg[k]
		if v != 'y': continue

if build_linux or '--build-linux' in sys.argv:
	# Use config file from tiny-qemu-virtio-kernel-config if it exists
	# Otherwise copy existing config if linux.config exists, otherwise use .config
	config_file = 'tiny-qemu-virtio-kernel-config/config-6.2-ubuntu-hwe'
	if os.path.isfile(config_file):
		# print(f'Using kernel config file: {config_file}')
		os.system(f'cp -v {config_file} ./linux/.config')
	elif os.path.isfile('./linux.config'):
		os.system('cp -v ./linux.config ./linux/.config')
	else:
		# If no linux.config, try to use existing .config or create from defconfig
		if not os.path.isfile('./linux/.config'):
			# print('No linux.config or linux/.config found, creating from defconfig...')
			os.system('cd linux && make ARCH=x86_64 defconfig')
	
	# Read current config and ensure networking is enabled
	if os.path.isfile('./linux/.config'):
		cfg_content = open('./linux/.config', 'rb').read().decode('utf-8')
		cfg = parse_linux_config(cfg_content)
		
		# Ensure networking options are enabled
		networking_opts = [
			'CONFIG_NET', 'CONFIG_INET', 'CONFIG_NET_CORE', 'CONFIG_PACKET',
			'CONFIG_UNIX', 'CONFIG_INET_UDP_DIAG', 'CONFIG_IP_MULTICAST',
			'CONFIG_VIRTIO', 'CONFIG_VIRTIO_PCI', 'CONFIG_VIRTIO_NET',
			'CONFIG_VIRTIO_MENU', 'CONFIG_PCI', 'CONFIG_PCI_MSI',
			'CONFIG_PCI_MSI_IRQ_DOMAIN', 'CONFIG_DEVTMPFS', 'CONFIG_DEVTMPFS_MOUNT'
		]
		
		for opt in networking_opts:
			cfg[opt] = 'y'
		
		# Write updated config (preserve original structure with comments)
		# Read original to preserve comments and order
		original_lines = cfg_content.splitlines()
		config_lines = []
		seen_opts = set()
		
		# First, add all original lines (preserving comments and structure)
		for ln in original_lines:
			ln_stripped = ln.strip()
			if ln_stripped.startswith('#') or not ln_stripped:
				config_lines.append(ln)
			elif '=' in ln_stripped:
				key = ln_stripped[:ln_stripped.index('=')]
				if key in cfg:
					config_lines.append(key + '=' + cfg[key])
					seen_opts.add(key)
				else:
					config_lines.append(ln)
			else:
				config_lines.append(ln)
		
		# Add any new options that weren't in the original
		for opt in networking_opts:
			if opt not in seen_opts:
				config_lines.append(opt + '=y')
		
		out = '\n'.join(config_lines)
		open('./linux/.config', 'wb').write(out.encode('utf-8'))
		# print('Updated kernel config with networking support')
	
	os.system('cd linux && make -j1')
	#sys.exit()

#init = '''
#print("hi")
#'''
#open('/tmp/init', 'wb').write(init.encode('utf-8'))

cpio = '/tmp/root.cpio'
cmd = [
	'cpio',
	'--create',
	'--format=newc',  #(SVR4) portable format, which supports file systems having more than 65536 i‐nodes. (4294967295 bytes)
	#'-o',
	#'-H',
	#'newc',
	#'--no-absolute-filenames',
	#'--make-directories',
	#'--sparse',
	#'--file=%s' % cpio,
	#'.',
	#'-o',

	#'--create',
	#'./init',
]
#print(cmd)
#subprocess.check_call(cmd, cwd='/tmp')


#use_hash_seed
#export PYTHONHASHSEED=0

# _PyCoreConfig_InitCompatConfig()
#API_COMPAT = 1
# _PyCoreConfig_InitPythonConfig()
#API_PYTHON = 2
# _PyCoreConfig_InitIsolatedConfig()
#API_ISOLATED = 3

test = r'''
#include <stdio.h>


#ifndef Py_BUILD_CORE_MODULE
#  define Py_BUILD_CORE_MODULE
#endif
#define PY_SSIZE_T_CLEAN

#include <Python.h>

#include "pycore_initconfig.h"    // _PyConfig_InitCompatConfig()
#include "pycore_runtime.h"       // _PyRuntime
#include "pycore_import.h"        // _PyImport_FrozenBootstrap


int main() {
 // printf("hello kernel!!!!\n");
	// required to bypass _Py_HashRandomization_Init in bootstrap_hash.c
	// calls some other program or /dev/urandom maybe? see pyurandom
	setenv("PYTHONHASHSEED", "420", 1);
	setenv("PYTHONUTF8", "1", 1);
	setenv("PYTHONIOENCODING", "utf-8:surrogateescape", 1);
	setenv("PYTHONPATH", "/", 1);
	setenv("PYTHONHOME", "/", 1);


PyStatus status;

status = _PyRuntime_Initialize();
if (_PyStatus_EXCEPTION(status)) {
	Py_ExitStatusException(status);
}
_PyRuntimeState *runtime = &_PyRuntime;


PyConfig config;
_PyConfig_InitCompatConfig(&config);
//config.isolated = 1;  // isolated forces use_environment to 0
config.site_import = 0;
config.write_bytecode = 0;
config.verbose = 1;
config.user_site_directory = 0;
config.parse_argv = 0;
config.use_environment = 1;
config.filesystem_encoding = L"utf-8";

	//sleep(10);
	//Py_SetProgramName("");  /* optional but recommended */
	//Py_Initialize();
// printf("py init compat config ok!!!!\n");

status = Py_InitializeFromConfig(&config);

// printf("py init from config ok!!!!\n");

if (_PyStatus_EXCEPTION(status)) {
 // printf("PROBLEM!!!!\n");
	Py_ExitStatusException(status);
}


PyConfig_Clear(&config);
// printf("py init run test...\n");

//PyRun_SimpleString("print('hi from python')");


 // printf("TEST OK!!!!\n");
	Py_FinalizeEx();
 // printf("EXIT OK!!!!\n");
	return 0;
}
'''

## https://stackoverflow.com/questions/67891197/ctypes-cpython-39-x86-64-linux-gnu-so-undefined-symbol-pyfloat-type-in-embedd
test_py = r'''
import ctypes
# print(ctypes)
dll = ctypes.CDLL("")
# print(dll)
# print(dll.fopen)
'''

# Network setup wrapper - configures guest network interface when using TAP
network_setup_init = r'''
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <linux/if.h>
#include <linux/if_arp.h>
#include <sys/mount.h>
#include <errno.h>
#include <fcntl.h>
#include <dirent.h>

#define GUEST_IP "192.168.100.2"
#define GUEST_NETMASK "255.255.255.0"
#define GUEST_NETWORK "192.168.100.0"
#define GUEST_PREFIX_LEN 24

/* Mount /proc if not already mounted */
int mount_proc(void) {
    /* Check if /proc is already mounted */
    if (access("/proc/version", F_OK) == 0) {
        return 0; /* Already mounted */
    }
    
    /* Create /proc directory if it doesn't exist */
    if (mkdir("/proc", 0555) < 0 && errno != EEXIST) {
        // fprintf(stderr, "WARNING: Failed to create /proc directory: %s\n", strerror(errno));
    }
    
    /* Mount /proc using mount() system call */
    if (mount("proc", "/proc", "proc", 0, NULL) < 0) {
        if (errno == EBUSY) {
            /* Already mounted, that's fine */
            return 0;
        }
        // fprintf(stderr, "WARNING: Failed to mount /proc: %s\n", strerror(errno));
        return -1;
    }
    
    return 0;
}

/* Find the first network interface using /proc/net/dev (doesn't require /sys) */
int find_network_interface(char *ifname, size_t ifname_len) {
    FILE *net_dev;
    char line[256];
    int retries = 10;
    int delay_us = 200000; /* 200ms */
    
    /* First, make sure /proc is mounted */
    if (mount_proc() < 0) {
        // fprintf(stderr, "WARNING: Could not mount /proc, trying anyway...\n");
    }
    
    /* Retry a few times - network interface might not be ready immediately */
    while (retries > 0) {
        net_dev = fopen("/proc/net/dev", "r");
        if (!net_dev) {
            retries--;
            if (retries > 0) {
                usleep(delay_us);
                continue;
            }
            // fprintf(stderr, "ERROR: Cannot open /proc/net/dev: %s\n", strerror(errno));
            return -1;
        }
        
        /* Skip header lines */
        if (fgets(line, sizeof(line), net_dev) == NULL) {
            fclose(net_dev);
            retries--;
            if (retries > 0) {
                usleep(delay_us);
                continue;
            }
            return -1;
        }
        if (fgets(line, sizeof(line), net_dev) == NULL) {
            fclose(net_dev);
            retries--;
            if (retries > 0) {
                usleep(delay_us);
                continue;
            }
            return -1;
        }
        
        /* Read interface lines */
        while (fgets(line, sizeof(line), net_dev)) {
            char *colon = strchr(line, ':');
            if (!colon) continue;
            
            /* Extract interface name (everything before ':') */
            char *name_start = line;
            /* Skip leading whitespace */
            while (*name_start == ' ' || *name_start == '\t') {
                name_start++;
            }
            
            size_t name_len = colon - name_start;
            /* Trim trailing whitespace */
            while (name_len > 0 && (name_start[name_len - 1] == ' ' || name_start[name_len - 1] == '\t')) {
                name_len--;
            }
            
            if (name_len == 0) continue;
            if (name_len >= ifname_len) name_len = ifname_len - 1;
            
            memcpy(ifname, name_start, name_len);
            ifname[name_len] = '\0';
            
            /* Skip lo (loopback) */
            if (strcmp(ifname, "lo") == 0) {
                continue;
            }
            
            /* Found a network interface */
            fclose(net_dev);
            return 0;
        }
        
        fclose(net_dev);
        
        retries--;
        if (retries > 0) {
            usleep(delay_us);
        }
    }
    
    return -1;
}

/* Configure network interface using ioctl */
int configure_interface(const char *ifname, const char *ip_str, const char *netmask_str) {
    int sockfd;
    struct ifreq ifr;
    struct sockaddr_in *sin;
    struct in_addr ip, netmask;
    
    /* Create socket for ioctl */
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd < 0) {
        // fprintf(stderr, "ERROR: Failed to create socket: %s\n", strerror(errno));
        return -1;
    }
    
    /* Get interface name */
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
    
    /* Get interface flags */
    if (ioctl(sockfd, SIOCGIFFLAGS, &ifr) < 0) {
        // fprintf(stderr, "ERROR: Failed to get interface flags for %s: %s\n", ifname, strerror(errno));
        close(sockfd);
        return -1;
    }
    
    /* Set IP address */
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
    sin = (struct sockaddr_in *)&ifr.ifr_addr;
    sin->sin_family = AF_INET;
    
    if (inet_aton(ip_str, &ip) == 0) {
        // fprintf(stderr, "ERROR: Invalid IP address: %s\n", ip_str);
        close(sockfd);
        return -1;
    }
    sin->sin_addr = ip;
    
    if (ioctl(sockfd, SIOCSIFADDR, &ifr) < 0) {
        // fprintf(stderr, "ERROR: Failed to set IP address for %s: %s\n", ifname, strerror(errno));
        close(sockfd);
        return -1;
    }
    
    /* Set netmask */
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
    sin = (struct sockaddr_in *)&ifr.ifr_netmask;
    sin->sin_family = AF_INET;
    
    if (inet_aton(netmask_str, &netmask) == 0) {
        // fprintf(stderr, "ERROR: Invalid netmask: %s\n", netmask_str);
        close(sockfd);
        return -1;
    }
    sin->sin_addr = netmask;
    
    if (ioctl(sockfd, SIOCSIFNETMASK, &ifr) < 0) {
        // fprintf(stderr, "ERROR: Failed to set netmask for %s: %s\n", ifname, strerror(errno));
        close(sockfd);
        return -1;
    }
    
    /* Bring interface up */
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
    if (ioctl(sockfd, SIOCGIFFLAGS, &ifr) < 0) {
        // fprintf(stderr, "ERROR: Failed to get interface flags: %s\n", strerror(errno));
        close(sockfd);
        return -1;
    }
    
    /* Bring interface up - only set IFF_UP, not IFF_RUNNING (kernel sets that) */
    ifr.ifr_flags |= IFF_UP;
    if (ioctl(sockfd, SIOCSIFFLAGS, &ifr) < 0) {
        // fprintf(stderr, "ERROR: Failed to bring interface up: %s\n", strerror(errno));
        close(sockfd);
        return -1;
    }
    
    /* Verify the configuration */
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
    
    /* Check if IP was set correctly */
    sin = (struct sockaddr_in *)&ifr.ifr_addr;
    if (ioctl(sockfd, SIOCGIFADDR, &ifr) < 0) {
        // fprintf(stderr, "WARNING: Could not verify IP address: %s\n", strerror(errno));
    } else {
        char actual_ip[INET_ADDRSTRLEN];
        if (inet_ntop(AF_INET, &sin->sin_addr, actual_ip, sizeof(actual_ip))) {
            // printf("Verified IP address: %s\n", actual_ip);
            if (strcmp(actual_ip, ip_str) != 0) {
                // fprintf(stderr, "WARNING: IP mismatch! Expected %s, got %s\n", ip_str, actual_ip);
            }
        }
    }
    
    /* Check interface flags */
    memset(&ifr, 0, sizeof(ifr));
    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
    if (ioctl(sockfd, SIOCGIFFLAGS, &ifr) < 0) {
        // fprintf(stderr, "WARNING: Could not verify interface flags: %s\n", strerror(errno));
    } else {
        if (ifr.ifr_flags & IFF_UP) {
            // printf("Interface %s is UP\n", ifname);
        } else {
            // fprintf(stderr, "ERROR: Interface %s is not UP!\n", ifname);
            close(sockfd);
            return -1;
        }
    }
    
    close(sockfd);
    return 0;
}

/* Add route - kernel auto-creates local route when IP is set, so this is optional */
int add_route(const char *network, const char *netmask, const char *ifname) {
    /* Kernel automatically creates a local route when we set the IP address */
    /* So we don't need to explicitly add a route */
    (void)network;
    (void)netmask;
    (void)ifname;
    return 0;
}

int main(int argc, char *argv[]) {
    char ifname[IFNAMSIZ];
    int use_tap = 0;
    
    /* Check if we should set up networking (TAP mode) */
    /* For now, always try to set up networking when using TAP */
    /* We can check an environment variable or argument later */
    if (argc > 1 && strcmp(argv[1], "--no-network") == 0) {
        use_tap = 0;
    } else {
        /* Try to set up networking - it's safe to do even if not using TAP */
        use_tap = 1;
    }
    
    if (use_tap) {
        // printf("Setting up network interface...\n");
        fflush(stdout);
        fflush(stderr);
        
        /* Find network interface */
        if (find_network_interface(ifname, sizeof(ifname)) < 0) {
            // fprintf(stderr, "ERROR: No network interface found!\n");
            // fprintf(stderr, "       Network interface may not be ready yet.\n");
            // fprintf(stderr, "       Continuing anyway - echo server may not work.\n");
            fflush(stderr);
            /* Continue - echo server might work without network config */
        } else {
            // printf("Found network interface: %s\n", ifname);
            fflush(stdout);
            
            /* Configure interface */
            if (configure_interface(ifname, GUEST_IP, GUEST_NETMASK) < 0) {
                // fprintf(stderr, "ERROR: Failed to configure network interface!\n");
                // fprintf(stderr, "       Check permissions and interface status.\n");
                // fprintf(stderr, "       Continuing anyway - echo server may not work.\n");
                fflush(stderr);
                /* Continue - echo server might work without network config */
            } else {
                // printf("Configured %s with IP %s/%s\n", ifname, GUEST_IP, GUEST_NETMASK);
                fflush(stdout);
                
                /* Try to add route (non-critical) */
                add_route(GUEST_NETWORK, GUEST_NETMASK, ifname);
                
                /* Give the interface a moment to stabilize */
                // printf("Waiting for interface to stabilize...\n");
                fflush(stdout);
                usleep(1000000); /* 1 second - give more time for interface to be ready */
                
                /* Verify interface is still up and has IP */
                int sockfd = socket(AF_INET, SOCK_DGRAM, 0);
                if (sockfd >= 0) {
                    struct ifreq ifr;
                    memset(&ifr, 0, sizeof(ifr));
                    strncpy(ifr.ifr_name, ifname, IFNAMSIZ - 1);
                    if (ioctl(sockfd, SIOCGIFFLAGS, &ifr) == 0) {
                        if (ifr.ifr_flags & IFF_UP) {
                            // printf("Interface %s verified UP\n", ifname);
                        } else {
                            // fprintf(stderr, "WARNING: Interface %s is not UP after configuration!\n", ifname);
                        }
                    }
                    close(sockfd);
                }
                
                // printf("Network setup complete. Starting echo server...\n");
                fflush(stdout);
            }
        }
    }
    
    /* Execute echo server */
    /* If echo_server exists, use it, otherwise exec /init (old behavior) */
    if (access("/echo_server", F_OK) == 0) {
        // fprintf(stderr, "Executing /echo_server...\n");
        fflush(stderr);
        execv("/echo_server", (char *[]){"/echo_server", NULL});
    } else {
        /* Fallback: try to exec original init if it's the echo server */
        // fprintf(stderr, "Trying /init_orig...\n");
        fflush(stderr);
        execv("/init_orig", (char *[]){"/init_orig", NULL});
    }
    
    /* If we get here, exec failed */
    // fprintf(stderr, "ERROR: Failed to exec echo server: %s\n", strerror(errno));
    // fprintf(stderr, "       Tried: /echo_server and /init_orig\n");
    return 1;
}
'''

test_echo_server = r'''
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <errno.h>
#include <stdbool.h>

#define BUFFER_SIZE 4096
#define MAX_HOSTNAME_LEN 256

static volatile bool running = true;
static int sockfd = -1;

static struct {
    unsigned long packets_received;
    unsigned long packets_sent;
    unsigned long errors;
} stats = {0, 0, 0};

void signal_handler(int sig) {
    (void)sig;
    // printf("\n\nShutting down echo server...\n");
    running = false;
    if (sockfd >= 0) {
        close(sockfd);
        sockfd = -1;
    }
}

void print_stats(void) {
    // printf("\n");
    // printf("============================================================\n");
    // printf("Echo Server Statistics\n");
    // printf("============================================================\n");
    // printf("Packets received: %lu\n", stats.packets_received);
    // printf("Packets echoed:   %lu\n", stats.packets_sent);
    // printf("Errors:           %lu\n", stats.errors);
    // printf("============================================================\n");
}

int resolve_host(const char *hostname, struct sockaddr_in *addr) {
    struct hostent *he;
    struct in_addr ipv4_addr;
    
    /* Try to parse as IP address first (handles 0.0.0.0, 127.0.0.1, etc.) */
    if (inet_aton(hostname, &ipv4_addr) != 0) {
        addr->sin_addr = ipv4_addr;
        return 0;
    }
    
    /* Try to resolve as hostname (may not work in minimal environment) */
    he = gethostbyname(hostname);
    if (he == NULL) {
        return -1;
    }
    
    if (he->h_addrtype != AF_INET) {
        return -1;
    }
    
    memcpy(&addr->sin_addr, he->h_addr_list[0], he->h_length);
    return 0;
}

int run_server(const char *host, int port) {
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);
    char buffer[BUFFER_SIZE];
    ssize_t bytes_received, bytes_sent;
    char client_ip[INET_ADDRSTRLEN];
    char server_ip[INET_ADDRSTRLEN];
    int opt = 1;
    
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd < 0) {
        // fprintf(stderr, "ERROR: Failed to create socket: %s\n", strerror(errno));
        return 1;
    }
    
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        // fprintf(stderr, "WARNING: Failed to set SO_REUSEADDR: %s\n", strerror(errno));
    }
    
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    
    if (resolve_host(host, &server_addr) < 0) {
        // fprintf(stderr, "ERROR: Failed to resolve host '%s': %s\n", host, strerror(errno));
        close(sockfd);
        return 1;
    }
    
    if (bind(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        if (errno == EACCES) {
            // fprintf(stderr, "ERROR: Permission denied binding to port %d\n", port);
            // fprintf(stderr, "Port %d may require root privileges.\n", port);
            // fprintf(stderr, "Try using a port >= 1024 (e.g., 8080) or run with sudo:\n");
            // fprintf(stderr, "  sudo ./echo_server %s %d\n", host, port);
        } else {
            // fprintf(stderr, "ERROR: Failed to bind to %s:%d: %s\n", host, port, strerror(errno));
            if (port < 1024) {
                // fprintf(stderr, "Note: Ports < 1024 typically require root privileges on Linux\n");
            }
        }
        close(sockfd);
        return 1;
    }
    
    socklen_t server_len = sizeof(server_addr);
    if (getsockname(sockfd, (struct sockaddr *)&server_addr, &server_len) < 0) {
        // fprintf(stderr, "WARNING: Failed to get socket name: %s\n", strerror(errno));
        inet_ntop(AF_INET, &server_addr.sin_addr, server_ip, INET_ADDRSTRLEN);
    } else {
        inet_ntop(AF_INET, &server_addr.sin_addr, server_ip, INET_ADDRSTRLEN);
    }
    
    // printf("============================================================\n");
    // printf("UDP Echo Server\n");
    // printf("============================================================\n");
    // printf("Listening on: %s:%d\n", server_ip, ntohs(server_addr.sin_port));
    // printf("Press Ctrl+C to stop\n");
    // printf("============================================================\n");
    // printf("\n");
    fflush(stdout);
    
    while (running) {
        bytes_received = recvfrom(sockfd, buffer, BUFFER_SIZE - 1, 0,
                                  (struct sockaddr *)&client_addr, &client_len);
        
        if (bytes_received < 0) {
            if (running) {
                stats.errors++;
                // fprintf(stderr, "ERROR: Socket error: %s\n", strerror(errno));
            }
            continue;
        }
        
        stats.packets_received++;
        buffer[bytes_received] = '\0';
        
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        
        bytes_sent = sendto(sockfd, buffer, bytes_received, 0,
                           (struct sockaddr *)&client_addr, client_len);
        
        if (bytes_sent < 0) {
            stats.errors++;
            // fprintf(stderr, "ERROR: Failed to send echo to %s:%d: %s\n",
                    // client_ip, ntohs(client_addr.sin_port), strerror(errno));
        } else {
            stats.packets_sent++;
            
            bool is_printable = true;
            for (ssize_t i = 0; i < bytes_received; i++) {
                if (buffer[i] < 32 || buffer[i] > 126) {
                    if (buffer[i] != '\n' && buffer[i] != '\r' && buffer[i] != '\t') {
                        is_printable = false;
                        break;
                    }
                }
            }
            
            if (is_printable && bytes_received > 0) {
                char display[51];
                size_t display_len = (bytes_received < 50) ? bytes_received : 50;
                memcpy(display, buffer, display_len);
                display[display_len] = '\0';
                // printf("[%lu] Echoed %zd bytes from %s:%d: %s\n",
                       // stats.packets_received, bytes_received,
                       // client_ip, ntohs(client_addr.sin_port), display);
            } else {
                // printf("[%lu] Echoed %zd bytes from %s:%d\n",
                       // stats.packets_received, bytes_received,
                       // client_ip, ntohs(client_addr.sin_port));
            }
        }
    }
    
    return 0;
}

int main(int argc, char *argv[]) {
    const char *host = "0.0.0.0";
    int port = 8023;
    
    /* Flush output immediately for debugging */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    
    // printf("Echo server starting...\n");
    fflush(stdout);
    
    if (argc >= 2) {
        host = argv[1];
    }
    if (argc >= 3) {
        port = atoi(argv[2]);
        if (port < 1 || port > 65535) {
            // fprintf(stderr, "ERROR: Port must be between 1 and 65535\n");
            return 1;
        }
    }
    
    // printf("Binding to %s:%d\n", host, port);
    fflush(stdout);
    
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    int result = run_server(host, port);
    
    print_stats();
    
    return result;
}
'''

test = r'''
#define PY_SSIZE_T_CLEAN

#include <Python.h>


    int main(int argc, char **argv)
    {
        PyStatus status;

        PyConfig config;
        PyConfig_InitPythonConfig(&config);
        config.isolated = 1;
config.filesystem_encoding = L"utf-8";
//config.verbose = 1;
config.stdio_encoding = L"utf-8";
config.stdio_errors = L"utf-8";

config.write_bytecode = 0;
config.site_import = 0;
config.user_site_directory = 0;
config.use_frozen_modules = 0;
config.use_hash_seed = 1;
config.hash_seed = 123;

        /* Decode command line arguments.
           Implicitly preinitialize Python (in isolated mode). */
        status = PyConfig_SetBytesArgv(&config, argc, argv);
        if (PyStatus_Exception(status)) {
            goto exception;
        }
  // printf("py preinit ok!!!!\n");

        status = Py_InitializeFromConfig(&config);
  // printf("py init from config ok!!!!\n");
        if (PyStatus_Exception(status)) {
            goto exception;
        }
  // printf("py init from config OK!!!!\n");

        //PyConfig_Clear(&config);
  // printf("py init run test!!!!\n");

		PyRun_SimpleString(R"RAWSTRING(%s)RAWSTRING");
        //return Py_RunMain();
        return 0;

    exception:
        //PyConfig_Clear(&config);
        if (PyStatus_IsExit(status)) {
            return status.exitcode;
        }
        /* Display the error message and exit the process with
           non-zero exit code */
        Py_ExitStatusException(status);
    }

''' % test_py

testok = r'''
#include <stdio.h>

int main(int argc, char **argv) {
 // printf("hello kernel!!!!!!!!!!!!!!!!!!!\n");

	return 0;
}
'''


## https://docs.python.org/3/extending/embedding.html#pure-embedding

#cmd = 'cd /tmp/root/ && find . | cpio --no-absolute-filenames --create --format=newc | gzip > /tmp/root.cpio.gz'

# Only set up Linux initrd if not using minikraft
# Minikraft doesn't need an initrd - it's a unikernel
if '--minikraft' not in sys.argv:
	if '--clean' in sys.argv:
		os.system('rm -rf /tmp/test')
		subprocess.run(['sudo', 'rm', '-rf', '/tmp/test'], check=False)
	# Ensure /tmp/test directory exists and is writable
	try:
		os.makedirs('/tmp/test', exist_ok=True)
	except (PermissionError, OSError):
		# If we can't create it, try with sudo
		subprocess.run(['sudo', 'mkdir', '-p', '/tmp/test'], check=False)
		# Try to fix ownership if needed
		try:
			import pwd
			current_user = pwd.getpwuid(os.getuid()).pw_name
			subprocess.run(['sudo', 'chown', '-R', current_user + ':' + current_user, '/tmp/test'], check=False)
		except:
			pass
	#os.system('touch /tmp/test/init')
	if not os.path.isdir('/tmp/test/usr/local/lib'):
		os.makedirs( '/tmp/test/usr/local/lib')
		os.system('cp -Rv /usr/local/lib/python3.15 /tmp/test/usr/local/lib/.')

	#if not os.path.isdir('/tmp/test/usr/lib'):
	#	os.makedirs( '/tmp/test/usr/lib')

	if not os.path.isdir('/tmp/test/lib'):
		os.makedirs('/tmp/test/lib')

	if not os.path.isdir('/tmp/test/lib64'):
		os.makedirs('/tmp/test/lib64')

	if not os.path.isdir('/tmp/test/lib/x86_64-linux-gnu/'):
		os.makedirs('/tmp/test/lib/x86_64-linux-gnu/')


	## https://stackoverflow.com/questions/45510948/how-to-launch-a-process-inside-a-minimal-linux-kernel-environment
	os.system('cp -v /usr/local/lib/libpython3.15.so.1.0 /tmp/test/lib/.')
	#os.system('cp -v /lib/x86_64-linux-gnu/libc.so.6 /tmp/test/lib/.')
	#os.system('cp -v /lib64/ld-linux-x86-64.so.2 /tmp/test/lib/.')  ## just a symlink
	#os.system('cp -v /lib/x86_64-linux-gnu/ld-linux-x86-64.so.2 /tmp/test/lib/.')

	os.system('cp -v /lib/x86_64-linux-gnu/libc.so.6 /tmp/test/lib/x86_64-linux-gnu/.')
	os.system('cp -v /lib/x86_64-linux-gnu/libm.so.6 /tmp/test/lib/x86_64-linux-gnu/.')
	os.system('cp -v /lib/x86_64-linux-gnu/libpthread.so.0 /tmp/test/lib/x86_64-linux-gnu/.')
	os.system('cp -v /lib/x86_64-linux-gnu/libdl.so.2 /tmp/test/lib/x86_64-linux-gnu/.')
	os.system('cp -v /lib/x86_64-linux-gnu/libutil.so.1 /tmp/test/lib/x86_64-linux-gnu/.')
	os.system('cp -v /lib/x86_64-linux-gnu/libffi.so.8 /tmp/test/lib/x86_64-linux-gnu/.')

	os.system('cp -v /lib/x86_64-linux-gnu/ld-linux-x86-64.so.2 /tmp/test/lib/x86_64-linux-gnu/.')
	os.system('cp -v /lib64/ld-linux-x86-64.so.2 /tmp/test/lib64/.')  ## just a symlink, but this required


## https://stackoverflow.com/questions/45510948/how-to-launch-a-process-inside-a-minimal-linux-kernel-environment


## https://stackoverflow.com/questions/58657036/where-is-linux-vdso-so-1-present-on-the-file-system

# test_echo_server = r'''
# int main (void)
# {
# }
# '''
# Only build Linux initrd if not using minikraft
# Minikraft doesn't need an initrd - it's a unikernel
if '--minikraft' not in sys.argv:
	# Write test.c file - handle permission issues
	try:
		with open('/tmp/test.c', 'wb') as f:
			f.write(test_echo_server.encode('utf-8'))
	except PermissionError:
		# If permission denied, try to fix ownership or use a temp file
		# print("Warning: Permission denied writing to /tmp/test.c")
		# print("         This may happen if you ran the script with sudo previously")
		# print("         Try: sudo rm /tmp/test.c")
		# Try to remove and recreate
		try:
			os.remove('/tmp/test.c')
			with open('/tmp/test.c', 'wb') as f:
				f.write(test_echo_server.encode('utf-8'))
		except:
			# print("Error: Could not write /tmp/test.c")
			sys.exit(1)
	# Echo server is a standalone C program, doesn't need Python
	if '--static' in sys.argv:
		cmd = 'gcc --static /tmp/test.c -o /tmp/test/echo_server -static-libgcc -lpthread -lm -Ofast -flto -march=native -fno-plt'.split()
	else:
		cmd = [
			'gcc',
			'/tmp/test.c', '-o', '/tmp/test/echo_server', 
			'-Ofast',
			'-flto',
			'-march=native',
			'-fno-plt',
			'-static-libgcc', 
			'-lpthread', 
			'-lm'
		]


	# print(cmd)
	subprocess.check_call( cmd )
	os.system('ldd /tmp/test/echo_server')
	os.system('chmod +x /tmp/test/echo_server')
	
	# Create network setup wrapper as init
	# Only set up network if using TAP mode
	use_tap = '--tap' in sys.argv
	if use_tap:
		# Write network setup wrapper
		with open('/tmp/init_network.c', 'wb') as f:
			f.write(network_setup_init.encode('utf-8'))
		
		# Compile network setup wrapper
		if '--static' in sys.argv:
			init_cmd = 'gcc --static /tmp/init_network.c -o /tmp/test/init -static-libgcc -Ofast -flto -march=native -fno-plt'.split()
		else:
			init_cmd = [
				'gcc',
				'/tmp/init_network.c', '-o', '/tmp/test/init',
				'-static-libgcc',
				'-Ofast',
				'-flto',
				'-march=native',
				'-fno-plt'
			]
		
		# print("Compiling network setup wrapper...")
		# print(init_cmd)
		subprocess.check_call(init_cmd)
		os.system('ldd /tmp/test/init')
		os.system('chmod +x /tmp/test/init')
	else:
		# No TAP - just use echo server as init
		os.system('cp /tmp/test/echo_server /tmp/test/init')
		os.system('chmod +x /tmp/test/init')
	
	# Remove any existing cpio archive before creating a new one (avoid permission issues)
	# Always try to remove with sudo first to handle cases where file was created by different user
	subprocess.run(['sudo', 'rm', '-f', '/tmp/root.cpio.gz', '/tmp/root.cpio'], check=False)
	try:
		os.remove('/tmp/root.cpio.gz')
	except:
		pass
	try:
		os.remove('/tmp/root.cpio')
	except:
		pass
	
	# Create cpio archive
	# Create in two steps to avoid pipe permission issues with redirection
	if '--run' in sys.argv:
		# print("Creating initrd archive...")
		# Step 1: Create cpio archive
		cpio_cmd = 'cd /tmp/test/ && find . | cpio --create --format=newc > /tmp/root.cpio'
		# print(f"Running: {cpio_cmd}")
		result = subprocess.run(cpio_cmd, shell=True).returncode
		if result != 0:
			# print(f"ERROR: Failed to create cpio archive (exit code: {result})")
			sys.exit(1)
		
		# Step 2: Compress with gzip
		gzip_cmd = 'gzip -f /tmp/root.cpio'
		# print(f"Running: {gzip_cmd}")
		result = subprocess.run(gzip_cmd, shell=True).returncode
		if result != 0:
			# print(f"ERROR: Failed to compress archive (exit code: {result})")
			sys.exit(1)
		
		if not os.path.exists('/tmp/root.cpio.gz'):
			# print("ERROR: /tmp/root.cpio.gz was not created")
			sys.exit(1)
		# print("✓ Successfully created /tmp/root.cpio.gz")
	else:
		os.system('readelf -S /tmp/test/init')
		cmd = 'cd /tmp/test/ && LD_PRELOAD=/tmp/test/lib/libpython3.15.so.1.0 ./init'
		# print(cmd)
		os.system(cmd)
		sys.exit()

use_tap = '--tap' in sys.argv
use_minikraft = '--minikraft' in sys.argv
use_echo = '--echo' in sys.argv

# Check for custom minikraft executable path
custom_minikraft_path = None
if '--minikraft-path' in sys.argv:
	minikraft_path_idx = sys.argv.index('--minikraft-path')
	if minikraft_path_idx + 1 < len(sys.argv):
		custom_minikraft_path = os.path.expanduser(sys.argv[minikraft_path_idx + 1])
		if not os.path.isfile(custom_minikraft_path):
			print(f"ERROR: Custom minikraft executable not found: {custom_minikraft_path}")
			sys.exit(1)
		print(f"Using custom minikraft executable: {custom_minikraft_path}")

if use_minikraft:
	# Only build if not using a custom path
	if custom_minikraft_path is None:
		# Check for --echo flag to run echo server test
		# Clean before building with --echo to ensure fresh build with correct flags
		if use_echo:
			# Clean first to ensure fresh build with APP_ARG_ECHO define
			clean_result = subprocess.run(['python3', 'build.py', 'clean'], 
			                             cwd='minikraft', capture_output=True, text=True)
			if clean_result.returncode != 0:
				print(f"WARNING: Clean failed: {clean_result.stderr}", file=sys.stderr)
		
		cmd = 'python3 build.py build'
		if use_tap:
			cmd += ' --network=tap'
		if use_echo:
			cmd += ' --echo'
		# Use check=False and manually check for real errors (not warnings)
		result = subprocess.run(cmd.split(), cwd = 'minikraft', capture_output=True, text=True)
	
		# Always print output so user can see what happened
		if result.stderr:
			print(result.stderr, file=sys.stderr, end='')
		if result.stdout:
			print(result.stdout, file=sys.stdout, end='')
	
		# Check if output contains warnings (which are OK) vs real errors
		combined = (result.stderr + result.stdout).lower()
	
		# Comprehensive warning detection - check for various warning formats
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
			'undefined reference to', 'cannot find -l', 'no input files'
		])
	
		# CRITICAL: Warnings should NEVER stop the build
		# If there are ANY warnings, always continue regardless of return code
		if has_warning:
			# Warnings are OK - always continue (even if returncode != 0)
			pass
		elif result.returncode != 0:
			# No warnings but non-zero return code
			if has_error:
				# Real error with no warnings - fail
				sys.exit(1)
			else:
				# Unknown non-zero exit but no clear error - be safe and continue
				# (build.py should handle this, but just in case)
				pass
		# else: returncode == 0, which is success - continue normally

		kernel = 'minikraft/build/minikraft.img'
	else:
		# Use custom minikraft executable
		kernel = custom_minikraft_path
	
	# Verify kernel file exists before proceeding
	if not os.path.exists(kernel):
		print(f"ERROR: Kernel image not found: {kernel}")
		print(f"       Make sure minikraft was built successfully.")
		if use_minikraft and custom_minikraft_path is None:
			print(f"       Expected location: minikraft/build/minikraft.img")
		sys.exit(1)
	
	# Minikraft echo server listens on port 8080
	guest_port = 8080
else:
	kernel = os.path.expanduser('./linux/arch/x86_64/boot/bzImage')
	# Linux echo server listens on port 8023
	guest_port = 8023

# User-mode networking doesn't require sudo
# Only TAP networking typically requires sudo
# NOTE: QEMU user-mode networking has known issues with UDP - packets may not be forwarded correctly
# Consider using TAP networking for reliable UDP support
use_sudo = False

if use_tap:
	# TAP networking - more reliable for UDP, requires sudo
	use_sudo = True
	tap_interface = 'tap0'
	if '--tap-interface' in sys.argv:
		tap_idx = sys.argv.index('--tap-interface')
		if tap_idx + 1 < len(sys.argv):
			tap_interface = sys.argv[tap_idx + 1]
	
	# Build QEMU command - minikraft doesn't need -initrd
	qemu_cmd_base = [
		QEMU_BIN,
		'-m', 'size=1G',
		'--no-reboot',
		'-kernel', kernel,
		'-device', 'virtio-net-pci,netdev=mynet0,mac=52:54:00:12:34:56,disable-legacy=off,disable-modern=off',
		'-trace', 'virtio*', '-D', '/tmp/qemu_trace.log',
		'-netdev', f'tap,id=mynet0,ifname={tap_interface},script=no,downscript=no,vhost=off',
	]
	
	# Minikraft needs BIOS for multiboot, Linux needs initrd and append
	if use_minikraft:
		# Try to find BIOS for multiboot (optional, QEMU has defaults)
		bios_paths = [
			"/usr/share/qemu/bios-256k.bin",
			"/usr/share/seabios/bios.bin",
			"/usr/share/qemu/seabios.bin"
		]
		for bios_path in bios_paths:
			if os.path.isfile(bios_path):
				# Insert BIOS before -kernel
				kernel_idx = qemu_cmd_base.index('-kernel')
				qemu_cmd_base.insert(kernel_idx, '-bios')
				qemu_cmd_base.insert(kernel_idx + 1, bios_path)
				break
	else:
		qemu_cmd_base.extend([
			'-initrd', '/tmp/root.cpio.gz',
			'-append', 'panic=1 console=ttyS0',
		])
	
	# print(f"Using TAP networking with interface: {tap_interface}")
	# print("Note: TAP networking requires sudo and a configured TAP interface")
	# if use_minikraft:
		# print(f"      Minikraft echo server listens on port {guest_port}")
		# print("      Minikraft uses static IP: 192.168.100.2")
		# print("      Make sure TAP interface is set up:")
		# print("        cd minikraft && sudo ./setup_tap.sh")
		# print("      Verify TAP interface is up:")
		# print(f"        ip addr show {tap_interface}")
		# print("      Test connectivity:")
		# print(f"        ping -c 1 192.168.100.2")
	# else:
		# print("      Guest IP will typically be 192.168.100.2 (configured via DHCP)")
else:
	# User-mode networking - easier setup but UDP can be unreliable
	# hostfwd syntax: hostfwd=udp:[hostaddr]:hostport-[guestaddr]:guestport
	# Using :: for hostaddr means bind to all host interfaces (0.0.0.0)
	# Forward host port to guest port (use same port for simplicity)
	host_port = guest_port
	hostfwd = f'hostfwd=udp::{host_port}-:{guest_port}'
	
	qemu_cmd_base = [
		QEMU_BIN,
		'-m', 'size=1G',
		'--no-reboot',
		'-kernel', kernel,
		'-device', 'virtio-net-pci,netdev=mynet0,mac=52:54:00:12:34:56',
		'-netdev', f'user,id=mynet0,{hostfwd}',
	]
	
	# Minikraft doesn't need initrd, Linux does
	if not use_minikraft:
		qemu_cmd_base.extend([
			'-initrd', '/tmp/root.cpio.gz',
			'-append', 'panic=1 console=ttyS0',
		])
	
	# print("Using user-mode networking (UDP may be unreliable)")
	# if use_minikraft:
		# print(f"      Port forwarding: host:{host_port} -> guest:{guest_port}")
		# print(f"      Minikraft echo server listens on port {guest_port}")
	# else:
		# print(f"      Port forwarding: host:{host_port} -> guest:{guest_port}")
	# print("For reliable UDP, use --tap option (requires TAP interface setup)")

# Verify TAP interface is set up if using TAP networking
if use_tap:
	# First, check if there's a QEMU process already using the TAP interface
	# This can happen if a previous run didn't exit cleanly
	# print(f"[DEBUG] Checking for existing QEMU processes using {tap_interface}...")
	try:
		ps_result = subprocess.run(['pgrep', '-f', f'qemu.*{tap_interface}'], 
		                          capture_output=True, text=True, check=False)
		if ps_result.returncode == 0 and ps_result.stdout.strip():
			pids = ps_result.stdout.strip().split('\n')
			# print(f"WARNING: Found {len(pids)} existing QEMU process(es) that may be using {tap_interface}")
			# print(f"         PIDs: {', '.join(pids)}")
			# print(f"         Attempting to terminate them...")
			for pid in pids:
				try:
					subprocess.run(['sudo', 'kill', '-TERM', pid], check=False, timeout=2)
				except:
					pass
			time.sleep(1)  # Give processes time to terminate
			# Check again and kill if still running
			ps_result2 = subprocess.run(['pgrep', '-f', f'qemu.*{tap_interface}'], 
			                           capture_output=True, text=True, check=False)
			if ps_result2.returncode == 0 and ps_result2.stdout.strip():
				pids2 = ps_result2.stdout.strip().split('\n')
				# print(f"         Some processes still running, killing forcefully...")
				for pid in pids2:
					try:
						subprocess.run(['sudo', 'kill', '-KILL', pid], check=False, timeout=2)
					except:
						pass
				time.sleep(0.5)
	except FileNotFoundError:
		# print("WARNING: 'pgrep' command not found, cannot check for existing QEMU processes")
		pass
	except Exception as e:
		# print(f"WARNING: Error checking for existing QEMU processes: {e}")
		pass
	
	# Now check if TAP interface exists and clean it up if needed
	check_tap_cmd = ['ip', 'link', 'show', tap_interface]
	try:
		result = subprocess.run(check_tap_cmd, capture_output=True, text=True, check=False)
		if result.returncode != 0:
			# print(f"TAP interface '{tap_interface}' not found, creating it...")
			# Try to create the TAP interface
			try:
				subprocess.run(['sudo', 'ip', 'tuntap', 'add', 'mode', 'tap', 'name', tap_interface], 
				             check=True, timeout=5)
				# print(f"✓ Created TAP interface '{tap_interface}'")
			except subprocess.CalledProcessError as e:
				# print(f"ERROR: Failed to create TAP interface '{tap_interface}': {e}")
				# print(f"       You may need to run manually:")
				# print(f"       sudo ip tuntap add mode tap name {tap_interface}")
				sys.exit(1)
			except Exception as e:
				# print(f"ERROR: Failed to create TAP interface '{tap_interface}': {e}")
				sys.exit(1)
		else:
			# Interface exists - check if it's in use and clean it up if needed
			if 'state UNKNOWN' in result.stdout or 'state DOWN' in result.stdout:
				# Interface exists but may be in a bad state - try to bring it down and up
				# print(f"[DEBUG] TAP interface '{tap_interface}' exists but may need cleanup...")
				try:
					# Bring it down first to release any resources
					subprocess.run(['sudo', 'ip', 'link', 'set', tap_interface, 'down'], 
					             check=False, timeout=2)
					time.sleep(0.2)
				except:
					pass
			
			# Check if IP is configured, add if not
			check_ip_cmd = ['ip', 'addr', 'show', tap_interface]
			ip_result = subprocess.run(check_ip_cmd, capture_output=True, text=True, check=False)
			if ip_result.returncode == 0:
				if '192.168.100.1' not in ip_result.stdout:
					# print(f"Configuring IP address on {tap_interface}...")
					try:
						subprocess.run(['sudo', 'ip', 'addr', 'add', '192.168.100.1/24', 'dev', tap_interface], 
						             check=False, timeout=2)
					except:
						pass
			
			# Bring interface up
			try:
				subprocess.run(['sudo', 'ip', 'link', 'set', tap_interface, 'up'], 
				             check=False, timeout=2)
				time.sleep(0.2)
				# print(f"✓ TAP interface '{tap_interface}' is ready")
			except:
				# print(f"WARNING: Could not bring {tap_interface} up, continuing anyway...")
				pass
			# Add static ARP entry for minikraft guest (MAC: 52:54:00:12:34:56, IP: 192.168.100.2)
			if use_minikraft:
				guest_mac = '52:54:00:12:34:56'
				guest_ip = '192.168.100.2'
				# print(f"Adding static ARP entry: {guest_ip} -> {guest_mac}")
				try:
					# First delete any existing entry
					subprocess.run(['sudo', 'ip', 'neigh', 'del', guest_ip, 'dev', tap_interface],
					             check=False, timeout=2, capture_output=True)
					# Add permanent ARP entry
					subprocess.run(['sudo', 'ip', 'neigh', 'add', guest_ip, 'lladdr', guest_mac,
					              'dev', tap_interface, 'nud', 'permanent'],
					             check=False, timeout=2)
					# print(f"✓ Static ARP entry added for {guest_ip}")
				except Exception as e:
					# print(f"WARNING: Could not add ARP entry: {e}")
					pass
	except FileNotFoundError:
		# print("WARNING: 'ip' command not found, cannot verify TAP interface")
		# print("         You may need to manually set up the TAP interface")
		pass

cmd = (['sudo'] + qemu_cmd_base) if use_sudo else qemu_cmd_base
if '--nographic' in sys.argv:
	# Use nographic mode - output goes to terminal
	cmd.append('-nographic')
elif '-append' in cmd:
	# Check if using serial console (Linux kernels)
	append_idx = cmd.index('-append')
	if append_idx + 1 < len(cmd) and 'console=ttyS0' in cmd[append_idx + 1]:
		# If using serial console but not nographic, redirect serial to stdio
		cmd.extend(['-serial', 'stdio'])
elif use_minikraft and '--nographic' not in sys.argv:
	# For minikraft, add serial console if not in nographic mode
	# Minikraft doesn't use -append, so we add serial console directly
	cmd.extend(['-serial', 'stdio'])
if '--kvm' in sys.argv:
	# faster
	cmd.append('-enable-kvm')

# ============================================================================
# Unikraft Support Functions
# ============================================================================

def check_kraft_installed():
	"""Check if kraft tool is installed"""
	kraft_path = shutil.which('kraft')
	if kraft_path:
		# print(f"Found kraft at: {kraft_path}")
		return kraft_path
	else:
		# print("Warning: kraft tool not found. Install it with:")
		# print("  # Recommended: Interactive installer")
		# print("  curl --proto '=https' --tlsv1.2 -sSf https://get.kraftkit.sh | sh")
		# print("")
		# print("  # Or for Debian/Ubuntu:")
		# print("  sudo apt-get update")
		# print("  sudo apt-get install ca-certificates curl gnupg lsb-release")
		# print("  sudo mkdir -p /etc/apt/keyrings")
		# print("  curl -fsSL https://deb.pkg.kraftkit.sh/gpg.key | sudo gpg --dearmor -o /etc/apt/keyrings/unikraft.gpg")
		# print("  echo \"deb [arch=$(dpkg --print-architecture) signed-by=/etc/apt/keyrings/unikraft.gpg] https://deb.pkg.kraftkit.sh /\" | sudo tee /etc/apt/sources.list.d/unikraft.list > /dev/null")
		# print("  sudo apt-get update")
		# print("  sudo apt-get install kraftkit")
		# print("")
		# print("  # Or download binary from: https://github.com/unikraft/kraftkit/releases/latest")
		return None

def setup_unikraft_app(app_name='helloworld', app_path=None):
	"""Initialize or use existing Unikraft application"""
	if app_path is None:
		app_path = f'./unikraft-{app_name}'
	
	if not os.path.isdir(app_path):
		# print(f"Creating Unikraft application: {app_name}")
		kraft_path = check_kraft_installed()
		if not kraft_path:
			# print("Error: kraft tool required for Unikraft")
			return None
		
		# Map app_name to Unikraft package name
		# Common packages: helloworld, nginx, redis, sqlite, python3, etc.
		# If app_name doesn't look like a package, try to construct one or use helloworld as default
		package_name = app_name
		if not package_name.startswith('unikraft.org/'):
			# Try common package names first
			common_packages = ['helloworld', 'nginx', 'redis', 'sqlite', 'python3']
			if app_name.lower() in common_packages:
				package_name = f'unikraft.org/{app_name.lower()}'
			else:
				# Default to helloworld if app_name doesn't match a known package
				# print(f"Warning: '{app_name}' may not be a valid Unikraft package name")
				# print(f"  Using 'helloworld' as default template")
				# print(f"  You can manually pull a package with: kraft pkg pull unikraft.org/<package-name>")
				package_name = 'unikraft.org/helloworld'
		else:
			# Already in correct format
			pass
		
		# Pull Unikraft application package
		cmd = [kraft_path, 'pkg', 'pull', package_name, '-o', app_path]
		# print(f"Running: {' '.join(cmd)}")
		try:
			subprocess.check_call(cmd, cwd=os.path.dirname(app_path) or '.')
		except subprocess.CalledProcessError as e:
			# print(f"Error: Failed to pull Unikraft application package")
			# print(f"  Package '{package_name}' may not exist or kraft pkg pull failed")
			# print(f"  Common packages: unikraft.org/helloworld, unikraft.org/nginx, unikraft.org/redis")
			# print(f"  You can manually pull a package with:")
			# print(f"    kraft pkg pull unikraft.org/helloworld -o {app_path}")
			# print(f"  If you have a C file, you may need to:")
			# print(f"    1. First pull a template: kraft pkg pull unikraft.org/helloworld -o {app_path}")
			# print(f"    2. Then add your C file to the app's source directory")
			return None
		except Exception as e:
			# print(f"Error: Unexpected error during Unikraft app initialization: {e}")
			return None
	# else:
		# print(f"Using existing Unikraft application: {app_path}")
	
	return app_path

def build_unikraft(app_path=None, target='qemu/x86_64', app_name=None, package_name=None):
	"""Build Unikraft application"""
	kraft_path = check_kraft_installed()
	if not kraft_path:
		# print("Error: kraft tool required for Unikraft")
		return None
	
	# If package_name is explicitly None and app_path exists, build from local directory
	# Otherwise, determine package name if needed
	if package_name is None and app_path and os.path.isdir(app_path):
		# Check if it's a valid Unikraft project - build from local directory
		has_kraftfile = os.path.isfile(os.path.join(app_path, 'Kraftfile')) or \
		                os.path.isfile(os.path.join(app_path, 'Makefile')) or \
		                os.path.isdir(os.path.join(app_path, '.unikraft'))
		
		if has_kraftfile:
			# print(f"Building Unikraft application from local directory: {app_path}")
			# Try using kraft build first
			if os.path.isfile(os.path.join(app_path, 'Kraftfile')):
				cmd = [kraft_path, 'build', '--target', target]
				# print(f"Running: {' '.join(cmd)}")
				try:
					subprocess.check_call(cmd, cwd=app_path)
					# print(f"Build complete for local app: {app_path}")
					return app_path
				except subprocess.CalledProcessError as e:
					# print(f"Error: kraft build failed: {e}")
					return None
			# Try using make (traditional Unikraft build)
			elif os.path.isfile(os.path.join(app_path, 'Makefile')):
				# print("Using traditional make build...")
				cmd = ['make']
				# print(f"Running: {' '.join(cmd)}")
				try:
					subprocess.check_call(cmd, cwd=app_path)
					# print(f"Build complete for local app: {app_path}")
					return app_path
				except subprocess.CalledProcessError as e:
					# print(f"Error: make build failed: {e}")
					return None
	
	# Determine package name if not building from local directory
	if package_name is None:
		if app_name:
			# Map app_name to Unikraft package name
			common_packages = ['helloworld', 'nginx', 'redis', 'sqlite', 'python3']
			if app_name.lower() in common_packages:
				package_name = f'unikraft.org/{app_name.lower()}'
			else:
				# Default to helloworld
				package_name = 'unikraft.org/helloworld'
		else:
			package_name = 'unikraft.org/helloworld'
	
	# If app_path is provided and exists, build from directory
	# Otherwise, build directly from package name
	if app_path and os.path.isdir(app_path):
		# Check if it's a valid Unikraft project (has Kraftfile or .unikraft directory)
		has_kraftfile = os.path.isfile(os.path.join(app_path, 'Kraftfile')) or \
		                os.path.isfile(os.path.join(app_path, 'kraft.yaml')) or \
		                os.path.isdir(os.path.join(app_path, '.unikraft'))
		
		if has_kraftfile:
			# print(f"Building Unikraft application from directory: {app_path}")
			cmd = [kraft_path, 'build', '--target', target]
			# print(f"Running: {' '.join(cmd)}")
			try:
				subprocess.check_call(cmd, cwd=app_path)
			except subprocess.CalledProcessError as e:
				# print(f"Error: Build failed in directory {app_path}")
				return None
			
			# Find the built image
			build_dir = os.path.join(app_path, '.unikraft', 'build')
			if os.path.isdir(build_dir):
				for root, dirs, files in os.walk(build_dir):
					for f in files:
						if f.endswith('.img') or f == 'kernel' or 'qemu' in f.lower():
							img_path = os.path.join(root, f)
							if os.path.isfile(img_path):
								# print(f"Found Unikraft image: {img_path}")
								return img_path
			# print("Warning: Could not auto-detect image path in build directory")
			return None
		else:
			# Directory exists but not a valid Unikraft project, use package name instead
			# print(f"Warning: {app_path} exists but is not a valid Unikraft project")
			# print(f"Building from package: {package_name}")
			app_path = None
	
	# If package_name is None, we're building from a local app directory
	if package_name is None and app_path and os.path.isdir(app_path):
		# Check if it's a valid Unikraft project
		has_kraftfile = os.path.isfile(os.path.join(app_path, 'Kraftfile')) or \
		                os.path.isfile(os.path.join(app_path, 'Makefile')) or \
		                os.path.isdir(os.path.join(app_path, '.unikraft'))
		
		if has_kraftfile or os.path.isfile(os.path.join(app_path, 'Makefile')):
			# print(f"Building Unikraft application from local directory: {app_path}")
			# Try using kraft build first
			if os.path.isfile(os.path.join(app_path, 'Kraftfile')):
				cmd = [kraft_path, 'build', '--target', target]
				# print(f"Running: {' '.join(cmd)}")
				try:
					subprocess.check_call(cmd, cwd=app_path)
					# print(f"Build complete for local app: {app_path}")
					# Return app_path as identifier for local builds
					return app_path
				except subprocess.CalledProcessError as e:
					# print(f"Error: kraft build failed, trying make...")
					# Fall through to make
					pass			
			# Try using make (traditional Unikraft build)
			if os.path.isfile(os.path.join(app_path, 'Makefile')):
				# print("Using traditional make build...")
				cmd = ['make']
				# print(f"Running: {' '.join(cmd)}")
				try:
					subprocess.check_call(cmd, cwd=app_path)
					# print(f"Build complete for local app: {app_path}")
					return app_path
				except subprocess.CalledProcessError as e:
					# print(f"Error: make build failed: {e}")
					return None
		else:
			# print(f"Error: {app_path} is not a valid Unikraft project directory")
			return None
	
	# Build directly from package name using kraft run --no-start
	# This will pull and build the package without running it
	if not app_path:
		# print(f"Building Unikraft package: {package_name}")
		# Use kraft run with --no-start to build without running
		# Parse target format (e.g., "qemu/x86_64" -> --plat qemu --arch x86_64)
		cmd = [kraft_path, 'run', '--no-start']
		if '/' in target:
			plat, arch = target.split('/', 1)
			cmd.extend(['--plat', plat, '--arch', arch])
		else:
			# Fallback: try --target if format is different
			cmd.extend(['--target', target])
		cmd.append(package_name)
		# print(f"Running: {' '.join(cmd)}")
		try:
			subprocess.check_call(cmd)
		except subprocess.CalledProcessError as e:
			# print(f"Error: Build failed for package {package_name}")
			return None
		
		# When building from package, kraft handles the output
		# The built image is typically cached by kraft
		# print(f"Build complete for package: {package_name}")
		# print("Note: Built image is cached by kraft. Use 'kraft run' to execute it.")
		return package_name  # Return package name as identifier
	
	return None

def cleanup_kraft_network(kraft_path):
	"""Clean up leftover kraft processes and network interfaces"""
	try:
		# First, try to stop any running kraft instances using kraft command (if it works)
		try:
			ps_check = subprocess.run([kraft_path, 'ps'], capture_output=True, text=True, check=False, timeout=5)
			if ps_check.returncode == 0 and ps_check.stdout.strip():
				# There are running instances, try to remove them
				subprocess.run([kraft_path, 'rm', '-a'], capture_output=True, text=True, check=False, timeout=10)
		except (subprocess.TimeoutExpired, FileNotFoundError):
			pass
		
		# Kill any running kraft and qemu processes that might be holding locks
		# Use multiple methods to ensure we get all processes
		try:
			# Method 1: Kill kraft run processes
			subprocess.run(['sudo', 'pkill', '-9', '-f', 'kraft run'], 
			             capture_output=True, text=True, check=False, timeout=2)
			# Method 2: Kill qemu processes with kraftkit paths
			subprocess.run(['sudo', 'pkill', '-9', '-f', 'qemu.*kraftkit'], 
			             capture_output=True, text=True, check=False, timeout=2)
			subprocess.run(['sudo', 'pkill', '-9', '-f', '.local/share/kraftkit'], 
			             capture_output=True, text=True, check=False, timeout=2)
		except (subprocess.TimeoutExpired, FileNotFoundError):
			pass
		
		# Fallback: Use ps to find and kill processes
		try:
			ps_output = subprocess.run(['ps', 'aux'], capture_output=True, text=True, check=False, timeout=5)
			if ps_output.returncode == 0:
				for line in ps_output.stdout.split('\n'):
					# Look for kraft run processes and qemu processes with kraftkit paths
					if ('kraft run' in line and 'python' not in line and 'grep' not in line) or \
					   ('qemu-system-x86_64' in line and ('.local/share/kraftkit' in line or 'kraftkit' in line)):
						# Extract PID
						parts = line.split()
						if len(parts) > 1:
							try:
								pid = int(parts[1])
								# Try to kill the process
								subprocess.run(['sudo', 'kill', '-9', str(pid)], 
								             capture_output=True, text=True, check=False, timeout=1)
							except (ValueError, IndexError, subprocess.TimeoutExpired):
								pass
		except (subprocess.TimeoutExpired, Exception):
			pass
		
		# Small delay to let processes clean up
		time.sleep(1.5)
		
		# Remove kraft0 network if it exists (this will clean up interfaces)
		net_check = subprocess.run([kraft_path, 'net', 'list', 'kraft0'], 
		                          capture_output=True, text=True, check=False, timeout=5)
		if net_check.returncode == 0:
			# Network exists, try to remove it
			subprocess.run(['sudo', kraft_path, 'net', 'rm', 'kraft0'], 
			               capture_output=True, text=True, check=False, timeout=5)
		
		# Also try to clean up any leftover TAP interfaces manually
		# Get list of kraft interfaces
		ip_output = subprocess.run(['ip', 'link', 'show'], 
		                          capture_output=True, text=True, check=False, timeout=5)
		if ip_output.returncode == 0:
			# Find kraft interfaces (kraft0@if*)
			kraft_interfaces = re.findall(r'(\d+):\s+(kraft0@if\d+):', ip_output.stdout)
			for ifnum, ifname in kraft_interfaces:
				# Try to delete the interface
				subprocess.run(['sudo', 'ip', 'link', 'delete', ifname], 
				             capture_output=True, text=True, check=False, timeout=5)
	except subprocess.TimeoutExpired:
		# Ignore timeouts during cleanup
		pass
	except Exception:
		# Ignore errors during cleanup
		pass

def run_unikraft_qemu(app_path=None, image_path=None, app_name='helloworld', 
                     memory='512M', kvm=True, nographic=False, network=True, detach=False, use_tap=False):
	"""Run Unikraft application in QEMU"""
	kraft_path = check_kraft_installed()
	if not kraft_path:
		# print("Error: kraft tool required for Unikraft")
		return None
	
	# Clean up any leftover kraft processes/interfaces before starting
	# Always clean up, not just for TAP, to avoid database locks
	cleanup_kraft_network(kraft_path)
	
	# Determine package name if needed
	package_name = None
	if app_name:
		common_packages = ['helloworld', 'nginx', 'redis', 'sqlite', 'python3', 'echo-server']
		if app_name.lower() in common_packages:
			if app_name.lower() == 'echo-server':
				# Check if local echo-server app exists
				echo_server_path = './unikraft-echo-server'
				if os.path.isdir(echo_server_path):
					# Use local app instead of package
					app_path = echo_server_path
					package_name = None
				else:
					package_name = f'unikraft.org/{app_name.lower()}'
			else:
				package_name = f'unikraft.org/{app_name.lower()}'
		else:
			# If a test script is being used, check for local echo-server app
			if '--run' in sys.argv:
				echo_server_path = './unikraft-echo-server'
				if os.path.isdir(echo_server_path):
					# print("Note: Found local 'unikraft-echo-server' app (has networking and echo server)")
					# print("      Using it instead of helloworld package")
					app_path = echo_server_path
					package_name = None
				else:
					# print("WARNING: The 'helloworld' package doesn't include networking or an echo server!")
					# print("         It just prints 'Hello from Unikraft!' and exits.")
					# print("         For echo server testing, build the unikraft-echo-server app first.")
					# print("         Continuing with helloworld (packets will not echo back)...")
					package_name = 'unikraft.org/helloworld'
			else:
				package_name = 'unikraft.org/helloworld'
	
	if app_path is None:
		app_path = f'./unikraft-{app_name}'
	
	# Check if we're using local echo-server app
	if app_path and os.path.isdir(app_path) and 'echo-server' in app_path:
		package_name = None  # Force use of local app, not package
	
	# Build if image not provided
	if image_path is None or (isinstance(image_path, str) and not os.path.isfile(image_path)):
		# print("Building Unikraft application first...")
		# If package_name is None, we're using a local app directory
		if package_name is None:
			# Build from local directory
			image_path = build_unikraft(app_path, app_name=app_name, package_name=None)
		else:
			image_path = build_unikraft(app_path, app_name=app_name, package_name=package_name)
	
	# If build_unikraft returned a package name (string starting with "unikraft.org/")
	# use kraft run directly with the package name
	if isinstance(image_path, str) and image_path.startswith('unikraft.org/'):
		cmd = [kraft_path, 'run', '--no-prompt', image_path]
		
		if memory:
			cmd.extend(['--memory', memory])
		
		if not kvm or not os.path.exists('/dev/kvm'):
			cmd.append('--disable-acceleration')
		
		if nographic:
			cmd.append('--nographic')
		
		if not network:
			cmd.append('--no-network')
		elif use_tap:
			# Configure TAP networking for Unikraft
			# First, ensure the kraft0 network exists
			# Check if network exists, create if needed
			net_check = subprocess.run([kraft_path, 'net', 'list', 'kraft0'], 
			                          capture_output=True, text=True, check=False)
			network_configured = False
			if net_check.returncode != 0:
				# Network doesn't exist, try to create it with sudo
				# print("Creating kraft0 network for TAP networking...")
				# Try with sudo since network creation may need privileges
				net_create = subprocess.run(['sudo', kraft_path, 'net', 'create', 'kraft0'], 
				                           capture_output=True, text=True, check=False)
				if net_create.returncode != 0:
					# print(f"Warning: Could not create kraft0 network: {net_create.stderr}")
					# print("         Trying without network specification (kraft will use default networking)")
					# Don't add --network flag, let kraft handle it automatically
					network_configured = False
				else:
					# print("✓ kraft0 network created")
					network_configured = True
			else:
				# Network exists - but interfaces might be busy, try to recreate
				# Remove and recreate to ensure clean state
				subprocess.run(['sudo', kraft_path, 'net', 'rm', 'kraft0'], 
				             capture_output=True, text=True, check=False)
				# Small delay to let interfaces clean up
				time.sleep(0.5)
				# Recreate the network
				net_create = subprocess.run(['sudo', kraft_path, 'net', 'create', 'kraft0'], 
				                           capture_output=True, text=True, check=False)
				if net_create.returncode == 0:
					network_configured = True
				else:
					# If recreation failed, network might still work
					network_configured = True
			
			if network_configured:
				# Use kraft's network with IP address
				# kraft network format: <network>[:ip[/mask][:gw[:dns0[:dns1[:hostname[:domain]]]]]]
				cmd.extend(['--network', 'kraft0:192.168.100.2/24'])
				# print("Note: TAP networking configured for Unikraft")
				# print("      Network: kraft0")
				# print("      Guest IP: 192.168.100.2/24")
			else:
				# print("Note: Using kraft default networking (kraft0 network unavailable)")
				pass
			# Only warn if using helloworld package
			if isinstance(image_path, str) and image_path == 'unikraft.org/helloworld':
				# print("      WARNING: The 'helloworld' package doesn't include networking or an echo server!")
				# print("      It just prints 'Hello from Unikraft!' and exits.")
				# print("      For echo server testing, use: --app-path ./unikraft-echo-server")
				pass
		
		# print("=" * 50)
		# if detach:
			# print("Starting Unikraft in QEMU (background)")
		# else:
			# print("Starting Unikraft in QEMU")
		# print("=" * 50)
		# print(f"Running: {' '.join(cmd)}")
		# if not detach:
			# print("Press Ctrl+A then X to exit QEMU\n")
		
		if detach:
			# Use kraft's --detach flag for proper background execution
			cmd.append('--detach')
			# Set environment variable to suppress sudo warning
			env = os.environ.copy()
			env['KRAFTKIT_NO_WARN_SUDO'] = '1'
			
			# Capture output to log files
			unikraft_stdout_log = '/tmp/unikraft_stdout.log'
			unikraft_stderr_log = '/tmp/unikraft_stderr.log'
			try:
				# Clear old logs
				if os.path.exists(unikraft_stdout_log):
					os.remove(unikraft_stdout_log)
				if os.path.exists(unikraft_stderr_log):
					os.remove(unikraft_stderr_log)
				# Open log files
				stdout_file = open(unikraft_stdout_log, 'w')
				stderr_file = open(unikraft_stderr_log, 'w')
			except Exception as e:
				# print(f"Warning: Could not create log files: {e}")
				stdout_file = subprocess.DEVNULL
				stderr_file = subprocess.PIPE
			
			# print(f"Running: {' '.join(cmd)}")
			# Provide input to confirm selection if kraft prompts
			proc = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=stdout_file, stderr=stderr_file, env=env)
			# Send Enter to confirm the selected option
			try:
				proc.stdin.write(b'\n')
				proc.stdin.flush()
				proc.stdin.close()
			except:
				pass
			# print(f"Unikraft started in background (PID: {proc.pid})")
			print(f"Unikraft log files: {unikraft_stdout_log}, {unikraft_stderr_log}")
			print(f"Note: With --detach, use 'kraft logs <machine_name>' to see unikernel output")
			
			# Wait for kraft command to complete (--detach starts unikernel and exits)
			# Use a timeout to avoid hanging indefinitely
			print("Waiting for kraft run --detach to complete...")
			try:
				proc.wait(timeout=30)  # 30 second timeout
				print(f"kraft run --detach completed with exit code: {proc.returncode}")
			except subprocess.TimeoutExpired:
				print("⚠ ERROR: kraft run --detach timed out after 30 seconds!")
				print("           This usually means kraft is hanging.")
				print("           Checking logs and killing process...")
				# Check logs before killing
				if os.path.exists(unikraft_stdout_log):
					try:
						with open(unikraft_stdout_log, 'r') as f:
							output = f.read()
							if output:
								print("kraft stdout so far:")
								print(output)
					except:
						pass
				if os.path.exists(unikraft_stderr_log):
					try:
						with open(unikraft_stderr_log, 'r') as f:
							errors = f.read()
							if errors:
								print("kraft stderr so far:")
								print(errors)
					except:
						pass
				proc.kill()
				try:
					proc.wait(timeout=5)
				except:
					pass
				return None
			
			# Check if unikernel is actually running using kraft ps
			time.sleep(2)  # Give unikernel a moment to start
			ps_check = subprocess.run([kraft_path, 'ps'], 
			                         capture_output=True, text=True, check=False)
			
			if proc.returncode != 0:
				# kraft command failed - read error logs
				print(f"⚠ ERROR: Unikraft failed to start! Exit code: {proc.returncode}")
				if os.path.exists(unikraft_stderr_log):
					try:
						with open(unikraft_stderr_log, 'r') as f:
							errors = f.read()
							if errors:
								print("Unikraft stderr:")
								print(errors)
					except:
						pass
				if os.path.exists(unikraft_stdout_log):
					try:
						with open(unikraft_stdout_log, 'r') as f:
							output = f.read()
							if output:
								print("Unikraft stdout:")
								print(output)
					except:
						pass
				return None
			else:
				# kraft command succeeded - check if unikernel is running
				if ps_check.returncode == 0 and ps_check.stdout:
					# Check if there are running unikernels
					running_count = len([line for line in ps_check.stdout.split('\n') if line.strip() and not line.startswith('NAME')])
					if running_count > 0:
						# print(f"✓ Unikraft unikernel is running ({running_count} instance(s))")
						# Return a dummy process object to indicate success
						# We'll clean it up later using kraft ps/remove
						class DummyProc:
							def __init__(self):
								self.pid = None
							def poll(self):
								# Check if still running
								ps_check = subprocess.run([kraft_path, 'ps'], 
								                         capture_output=True, text=True, check=False)
								if ps_check.returncode == 0 and ps_check.stdout:
									running = len([line for line in ps_check.stdout.split('\n') 
									              if line.strip() and not line.startswith('NAME')])
									return None if running > 0 else 0
								return 0
						return DummyProc()
					else:
						# Unikernel may have exited immediately (e.g., helloworld just prints and exits)
						# Check logs to see what happened
						output_text = ""
						if os.path.exists(unikraft_stdout_log):
							try:
								with open(unikraft_stdout_log, 'r') as f:
									output_text = f.read()
							except:
								pass
						
						# If using helloworld, it's expected to exit immediately
						if isinstance(image_path, str) and image_path == 'unikraft.org/helloworld':
							print("⚠ Warning: 'helloworld' package started but exited immediately (this is expected)")
							print("           It just prints 'Hello from Unikraft!' and exits.")
							print("           For echo server testing, use: --app-path ./unikraft-echo-server")
							if output_text:
								print("Unikraft output:")
								print(output_text)
							return None
						else:
							print("⚠ Warning: kraft command succeeded but no unikernels are running")
							print("           Check logs to see what happened:")
							if output_text:
								print("Unikraft output:")
								print(output_text)
							return None
				else:
					# print("✓ Unikraft started (checking status...)")
					# Assume it's running if kraft command succeeded
					class DummyProc:
						def __init__(self):
							self.pid = None
						def poll(self):
							# Check if still running
							ps_check = subprocess.run([kraft_path, 'ps'], 
							                         capture_output=True, text=True, check=False)
							if ps_check.returncode == 0 and ps_check.stdout:
								running = len([line for line in ps_check.stdout.split('\n') 
								              if line.strip() and not line.startswith('NAME')])
								return None if running > 0 else 0
							return 0
					return DummyProc()
		else:
			subprocess.check_call(cmd)
			return None
	
	# Use kraft run if we have the app path (local app directory)
	if app_path and os.path.isdir(app_path):
		# Check if it's a valid Unikraft project
		has_kraftfile = os.path.isfile(os.path.join(app_path, 'Kraftfile')) or \
		                os.path.isfile(os.path.join(app_path, 'kraft.yaml')) or \
		                os.path.isdir(os.path.join(app_path, '.unikraft')) or \
		                os.path.isfile(os.path.join(app_path, 'Makefile'))
		
		if has_kraftfile:
			# If detaching, check if binary exists and build if needed
			if detach:
				build_dir = os.path.join(app_path, '.unikraft', 'build')
				import glob
				possible_binaries = glob.glob(os.path.join(build_dir, '*_qemu-x86_64'))
				if not possible_binaries:
					possible_binaries = glob.glob(os.path.join(build_dir, '*qemu-x86_64'))
				
				if not possible_binaries or not os.path.isfile(possible_binaries[0]):
					# Binary doesn't exist, need to build first
					print("Building Unikraft application...")
					build_result = build_unikraft(app_path, app_name=app_name, package_name=None)
					if build_result is None:
						print("ERROR: Failed to build Unikraft application")
						return None
					# Re-check for binary after build
					possible_binaries = glob.glob(os.path.join(build_dir, '*_qemu-x86_64'))
					if not possible_binaries:
						possible_binaries = glob.glob(os.path.join(build_dir, '*qemu-x86_64'))
					if not possible_binaries:
						print("ERROR: Build completed but binary not found")
						return None
			# Don't use --as flag - it's not a valid runner name
			# Instead, we'll handle the prompt by sending input to select the Kraftfile option
			cmd = [kraft_path, 'run', '--plat', 'qemu', '--arch', 'x86_64']
			
			if memory:
				cmd.extend(['--memory', memory])
			
			# Note: kraft run doesn't have --accel flag
			# KVM is enabled by default if available
			# Use --disable-acceleration only if KVM should be disabled
			if not kvm or not os.path.exists('/dev/kvm'):
				cmd.append('--disable-acceleration')
			
			if nographic:
				cmd.append('--nographic')
			
			if not network:
				cmd.append('--no-network')
			elif use_tap:
				# Configure TAP networking for local app
				# First, ensure the kraft0 network exists
				net_check = subprocess.run([kraft_path, 'net', 'list', 'kraft0'], 
				                          capture_output=True, text=True, check=False)
				if net_check.returncode != 0:
					# Network doesn't exist, try to create it with sudo
					print("Creating kraft0 network for TAP networking...")
					# Try with sudo since network creation may need privileges
					net_create = subprocess.run(['sudo', kraft_path, 'net', 'create', 'kraft0'], 
					                           capture_output=True, text=True, check=False)
					if net_create.returncode != 0:
						print(f"Warning: Could not create kraft0 network: {net_create.stderr}")
						print("         Network creation may require sudo privileges")
						print("         Trying without network specification (kraft will use default networking)")
						# Don't add --network flag, let kraft handle it automatically
						# This will use user-mode networking instead of TAP
						pass
					else:
						print("✓ kraft0 network created")
						# Use kraft's network with IP address
						# kraft network format: <network>[:ip[/mask][:gw[:dns0[:dns1[:hostname[:domain]]]]]]
						cmd.extend(['--network', 'kraft0:192.168.100.2/24'])
				else:
					# Network exists - verify it's working
					print("✓ kraft0 network exists")
					# Use kraft's network with IP address
					cmd.extend(['--network', 'kraft0:192.168.100.2/24'])
				# print("Note: TAP networking configured for Unikraft")
				# print("      Network: bridge:br0")
				# print("      Guest IP: 192.168.100.2")
			
			# Handle detach flag for local apps - run QEMU directly instead of using kraft run --detach
			if detach:
				# Find the built binary (should already be found/verified above)
				build_dir = os.path.join(app_path, '.unikraft', 'build')
				import glob
				possible_binaries = glob.glob(os.path.join(build_dir, '*_qemu-x86_64'))
				if not possible_binaries:
					possible_binaries = glob.glob(os.path.join(build_dir, '*qemu-x86_64'))
				
				if not possible_binaries:
					print(f"ERROR: Could not find built Unikraft binary in {build_dir}")
					print("       Expected pattern: *_qemu-x86_64 or *qemu-x86_64")
					return None
				
				binary_name = possible_binaries[0]
				# Check if it's executable
				if not os.access(binary_name, os.X_OK):
					# Make it executable
					os.chmod(binary_name, os.stat(binary_name).st_mode | 0o111)
				
				print(f"Using Unikraft binary: {binary_name}")
				
				# Build QEMU command to run the binary directly
				qemu_cmd = [QEMU_BIN, '-kernel', binary_name, '-m', memory]
				
				if kvm and os.path.exists('/dev/kvm'):
					qemu_cmd.extend(['-enable-kvm', '-cpu', 'host'])
				
				if nographic:
					qemu_cmd.append('-nographic')
				else:
					qemu_cmd.extend(['-serial', 'stdio'])
				
				# Configure networking
				if network:
					if use_tap:
						# TAP networking
						tap_interface = 'tap0'
						if '--tap-interface' in sys.argv:
							tap_idx = sys.argv.index('--tap-interface')
							if tap_idx + 1 < len(sys.argv):
								tap_interface = sys.argv[tap_idx + 1]
						
						# Ensure TAP interface exists and is up
						# Check if TAP interface exists
						tap_check = subprocess.run(['ip', 'link', 'show', tap_interface],
						                         capture_output=True, text=True, check=False)
						if tap_check.returncode != 0:
							print(f"Warning: TAP interface {tap_interface} does not exist")
							print(f"         You may need to create it manually or use user-mode networking")
							print(f"         Trying anyway...")
						
						qemu_cmd.extend([
							'-device', 'virtio-net-pci,netdev=mynet0,mac=52:54:00:12:34:56',
							'-netdev', f'tap,id=mynet0,ifname={tap_interface},script=no,downscript=no'
						])
					else:
						# User-mode networking with UDP port forwarding
						qemu_cmd.extend([
							'-device', 'virtio-net-pci,netdev=mynet0',
							'-netdev', 'user,id=mynet0,hostfwd=udp::8023-:8023'
						])
				
				# Capture output to log files
				unikraft_stdout_log = '/tmp/unikraft_stdout.log'
				unikraft_stderr_log = '/tmp/unikraft_stderr.log'
				try:
					# Clear old logs
					if os.path.exists(unikraft_stdout_log):
						os.remove(unikraft_stdout_log)
					if os.path.exists(unikraft_stderr_log):
						os.remove(unikraft_stderr_log)
					# Open log files
					stdout_file = open(unikraft_stdout_log, 'w')
					stderr_file = open(unikraft_stderr_log, 'w')
				except Exception as e:
					print(f"Warning: Could not create log files: {e}")
					stdout_file = subprocess.DEVNULL
					stderr_file = subprocess.PIPE
				
				print(f"Running QEMU: {' '.join(qemu_cmd)}")
				print(f"Unikraft log files: {unikraft_stdout_log}, {unikraft_stderr_log}")
				
				# Start QEMU in background
				print(f"Starting QEMU with Unikraft binary...")
				proc = subprocess.Popen(qemu_cmd, stdout=stdout_file, stderr=stderr_file)
				
				# Give QEMU a moment to start
				time.sleep(3)
				
				# Check if QEMU is still running
				if proc.poll() is not None:
					print(f"ERROR: QEMU exited immediately with code {proc.returncode}")
					# Read error logs
					if os.path.exists(unikraft_stderr_log):
						try:
							with open(unikraft_stderr_log, 'r') as f:
								errors = f.read()
								if errors:
									print("QEMU stderr:")
									print(errors)
						except:
							pass
					if os.path.exists(unikraft_stdout_log):
						try:
							with open(unikraft_stdout_log, 'r') as f:
								output = f.read()
								if output:
									print("QEMU stdout:")
									print(output)
						except:
							pass
					return None
				
				print(f"✓ Unikraft/QEMU started (PID: {proc.pid})")
				print(f"  Logs: {unikraft_stdout_log}, {unikraft_stderr_log}")
				
				# Show initial output
				if os.path.exists(unikraft_stdout_log):
					try:
						with open(unikraft_stdout_log, 'r') as f:
							output = f.read()
							if output.strip():
								print("\n--- Unikraft initial output ---")
								print(output, end='')
								print("--- End Unikraft output ---\n")
					except:
						pass
				
				# Return process object
				return proc
			else:
				# Not detaching - run in foreground (blocks)
				# print("=" * 50)
				# print("Starting Unikraft in QEMU")
				# print("=" * 50)
				# print(f"Running: {' '.join(cmd)}")
				# print("Press Ctrl+A then X to exit QEMU\n")
				
				subprocess.check_call(cmd, cwd=app_path)
				return None
	else:
		# Manual QEMU command if we have image path
		if not image_path or not os.path.isfile(image_path):
			# print("Error: No Unikraft image found")
			return
		
		cmd = [QEMU_BIN, '-kernel', image_path, '-m', memory]
		
		if kvm and os.path.exists('/dev/kvm'):
			cmd.extend(['-enable-kvm', '-cpu', 'host'])
		
		if nographic:
			cmd.append('-nographic')
		else:
			cmd.extend(['-serial', 'stdio'])
		
		if network:
			cmd.extend(['-netdev', 'user,id=net0', '-device', 'virtio-net-pci,netdev=net0'])
		
		# print("=" * 50)
		# print("Starting Unikraft in QEMU")
		# print("=" * 50)
		# print(f"Running: {' '.join(cmd)}")
		# print("Press Ctrl+A then X to exit QEMU\n")
		
		subprocess.check_call(cmd)

# ============================================================================
# Main execution
# ============================================================================

#open('/tmp/root.cpio.gz', 'wb')
if '--unikraft' in sys.argv or '--run-unikraft' in sys.argv or '--build-unikraft' in sys.argv:
	# Unikraft mode
	app_name = 'helloworld'
	app_path = None
	memory = '512M'
	kvm = '--no-kvm' not in sys.argv
	nographic = '--nographic' in sys.argv
	network = '--no-network' not in sys.argv
	
	# Parse app name if provided
	# Support @test_echo_server.c syntax for app_path
	for i, arg in enumerate(sys.argv):
		if arg == '--app' and i + 1 < len(sys.argv):
			app_name = sys.argv[i + 1]
		elif arg == '--app-path' and i + 1 < len(sys.argv):
			app_path = sys.argv[i + 1]
		elif arg == '--memory' and i + 1 < len(sys.argv):
			memory = sys.argv[i + 1]
		elif arg.startswith('@'):
			# Handle @test_echo_server.c syntax - treat as app_path if it's a directory
			test_path = arg[1:]  # Remove @ prefix
			if os.path.isdir(test_path):
				app_path = test_path
			elif test_path.endswith('.c'):
				# If it's a C file, use directory containing it or create app based on filename
				test_dir = os.path.dirname(test_path) if os.path.dirname(test_path) else '.'
				test_basename = os.path.splitext(os.path.basename(test_path))[0]
				# Try to find unikraft app directory
				potential_app_path = f'./unikraft-{test_basename}'
				if os.path.isdir(potential_app_path):
					app_path = potential_app_path
				else:
					app_name = test_basename
					app_path = None
	
	if '--setup-unikraft' in sys.argv:
		app_path = setup_unikraft_app(app_name, app_path)
		# if app_path:
			# print(f"Unikraft application ready at: {app_path}")
		sys.exit(0)
	
	if '--build-unikraft' in sys.argv:
		if app_path is None:
			app_path = f'./unikraft-{app_name}'
		# Determine package name
		common_packages = ['helloworld', 'nginx', 'redis', 'sqlite', 'python3']
		if app_name and app_name.lower() in common_packages:
			package_name = f'unikraft.org/{app_name.lower()}'
		else:
			# If --run is also specified, warn that helloworld doesn't have networking
			if '--run' in sys.argv:
				# print("WARNING: The 'helloworld' package doesn't include networking or an echo server!")
				# print("         It just prints 'Hello from Unikraft!' and exits.")
				# print("         For echo server testing, you need to build a custom Unikraft app.")
				# print("         Continuing with helloworld (packets will not echo back)...")
				package_name = 'unikraft.org/helloworld'
			else:
				package_name = 'unikraft.org/helloworld'
		image_path = build_unikraft(app_path, app_name=app_name, package_name=package_name)
		if image_path:
			# print(f"Build complete! Image: {image_path}")
			pass
		else:
			# print("Build failed. Please install kraft tool:")
			# print("  # Recommended: Interactive installer")
			# print("  curl --proto '=https' --tlsv1.2 -sSf https://get.kraftkit.sh | sh")
			# print("")
			# print("  # Or for Debian/Ubuntu:")
			# print("  sudo apt-get update")
			# print("  sudo apt-get install ca-certificates curl gnupg lsb-release")
			# print("  sudo mkdir -p /etc/apt/keyrings")
			# print("  curl -fsSL https://deb.pkg.kraftkit.sh/gpg.key | sudo gpg --dearmor -o /etc/apt/keyrings/unikraft.gpg")
			# print("  echo \"deb [arch=$(dpkg --print-architecture) signed-by=/etc/apt/keyrings/unikraft.gpg] https://deb.pkg.kraftkit.sh /\" | sudo tee /etc/apt/sources.list.d/unikraft.list > /dev/null")
			# print("  sudo apt-get update")
			# print("  sudo apt-get install kraftkit")
			# print("")
			# print("  # Or download binary from: https://github.com/unikraft/kraftkit/releases/latest")
			sys.exit(1)
		# Always exit after building
		# Note: --run flag is not compatible with Unikraft mode
		# if '--run' in sys.argv:
			# print("Warning: --run flag ignored when using Unikraft mode")
			# print("         Use --unikraft (without --run) to run Unikraft in QEMU")
		sys.exit(0)
	
	# Run Unikraft (only if --unikraft or --run-unikraft, not just --build-unikraft)
	if '--unikraft' in sys.argv or '--run-unikraft' in sys.argv:
		# Check if echo-server app exists and should be used (before building/running)
		echo_server_path = './unikraft-echo-server'
		if '--run' in sys.argv and os.path.isdir(echo_server_path):
			# Auto-detect and use echo-server app for testing
			# Only override if using default helloworld or if app_path doesn't exist
			if (app_path is None or not os.path.isdir(app_path) or 
			    'helloworld' in app_path.lower() or app_name == 'helloworld' or
			    (app_name and 'test_echo_server' in app_name.lower())):
				# print("Note: Auto-detected local 'unikraft-echo-server' app for echo server testing")
				app_path = echo_server_path
				app_name = 'echo-server'
				# Clear any package_name that might have been set
				package_name = None
		
		# If --run is also specified, run Unikraft in background and continue to test script
		if '--run' in sys.argv:
			# print("Running Unikraft in background for test script execution...")
			# Make sure we're using echo-server app if it exists
			echo_server_path = './unikraft-echo-server'
			if os.path.isdir(echo_server_path):
				current_app_path = app_path if app_path else f'./unikraft-{app_name}'
				if current_app_path != echo_server_path and (
				    app_path is None or not os.path.isdir(app_path) or 
				    'helloworld' in current_app_path.lower() or
				    app_name == 'helloworld' or
				    (app_name and 'test_echo_server' in app_name.lower())):
					# print("Note: Using local 'unikraft-echo-server' app for echo server testing")
					app_path = echo_server_path
					app_name = 'echo-server'
			
			use_tap = '--tap' in sys.argv
			unikraft_proc = run_unikraft_qemu(app_path=app_path, app_name=app_name, memory=memory,
			                                  kvm=kvm, nographic=nographic, network=network, detach=True, use_tap=use_tap)
			if unikraft_proc is None:
				# print("Error: Failed to start Unikraft in background")
				# print("       Check the error messages above for details")
				sys.exit(1)
			# Store PID in a file for cleanup
			unikraft_pid_file = '/tmp/mklinux_unikraft.pid'
			try:
				with open(unikraft_pid_file, 'w') as f:
					f.write(str(unikraft_proc.pid))
			except:
				pass
			# Give Unikraft a moment to start and verify it's running
			# print("Waiting for Unikraft to initialize...")
			for i in range(5):
				time.sleep(1)
				if unikraft_proc.poll() is not None:
					# print(f"⚠ ERROR: Unikraft process exited! Exit code: {unikraft_proc.returncode}")
					# Try to read error logs
					unikraft_stderr_log = '/tmp/unikraft_stderr.log'
					if os.path.exists(unikraft_stderr_log):
						try:
							with open(unikraft_stderr_log, 'r') as f:
								errors = f.read()
								# if errors:
									# print("Unikraft stderr:")
									# print(errors)
						except:
							pass
					sys.exit(1)
				# print(f"  {i+1}/5 seconds...")
			# print("✓ Unikraft appears to be running")
			# Continue to --run block to execute test script
		else:
			# Run Unikraft in foreground
			use_tap = '--tap' in sys.argv
			run_unikraft_qemu(app_path=app_path, app_name=app_name, memory=memory,
			                  kvm=kvm, nographic=nographic, network=network, use_tap=use_tap)
			sys.exit(0)

if '--run' in sys.argv:
	# Check if we're in Unikraft mode
	use_unikraft = '--unikraft' in sys.argv or '--run-unikraft' in sys.argv
	
	# Check if a test script is provided (starts with @)
	test_script = None
	test_script_args = []
	run_idx = sys.argv.index('--run')
	
	# Look for @ prefixed arguments after --run
	for i in range(run_idx + 1, len(sys.argv)):
		arg = sys.argv[i]
		if arg.startswith('@'):
			# Test script found
			test_script = arg[1:]  # Remove @ prefix
			# Collect remaining arguments for the test script
			test_script_args = sys.argv[i + 1:]
			break
		elif arg.startswith('-'):
			# Skip flags that belong to mklinux.py (like --kvm, --nographic)
			continue
	
	# If test script provided
	if test_script:
		# Handle special case: @test_echo_server.c - create test client for Unikraft
		if test_script == 'test_echo_server.c' or test_script.endswith('/test_echo_server.c'):
			if use_unikraft:
				# For Unikraft, create a test client that sends packets to the echo server
				test_client_code = r'''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>

int main(int argc, char *argv[]) {
    const char *server_ip = "192.168.100.2";
    int server_port = 8023;
    int num_packets = 10;
    
    if (argc >= 2) {
        server_ip = argv[1];
    }
    if (argc >= 3) {
        server_port = atoi(argv[2]);
    }
    if (argc >= 4) {
        num_packets = atoi(argv[3]);
    }
    
    int sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd < 0) {
        fprintf(stderr, "Failed to create socket: %s\n", strerror(errno));
        return 1;
    }
    
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(server_port);
    if (inet_aton(server_ip, &server_addr.sin_addr) == 0) {
        fprintf(stderr, "Invalid IP address: %s\n", server_ip);
        close(sockfd);
        return 1;
    }
    
    printf("Sending %d test packets to %s:%d\n", num_packets, server_ip, server_port);
    
    int received = 0;
    for (int i = 0; i < num_packets; i++) {
        char msg[64];
        snprintf(msg, sizeof(msg), "TEST_PACKET_%d", i);
        
        ssize_t sent = sendto(sockfd, msg, strlen(msg), 0,
                             (struct sockaddr *)&server_addr, sizeof(server_addr));
        if (sent < 0) {
            fprintf(stderr, "Failed to send packet %d: %s\n", i, strerror(errno));
            continue;
        }
        
        char buffer[1024];
        struct sockaddr_in from_addr;
        socklen_t from_len = sizeof(from_addr);
        
        fd_set readfds;
        struct timeval timeout;
        FD_ZERO(&readfds);
        FD_SET(sockfd, &readfds);
        timeout.tv_sec = 2;
        timeout.tv_usec = 0;
        
        if (select(sockfd + 1, &readfds, NULL, NULL, &timeout) > 0) {
            ssize_t recv_len = recvfrom(sockfd, buffer, sizeof(buffer) - 1, 0,
                                       (struct sockaddr *)&from_addr, &from_len);
            if (recv_len > 0) {
                buffer[recv_len] = '\0';
                if (strcmp(buffer, msg) == 0) {
                    printf("Packet %d: Sent and received %zd bytes\n", i, recv_len);
                    received++;
                } else {
                    printf("Packet %d: Mismatch (sent: %s, received: %s)\n", i, msg, buffer);
                }
            }
        } else {
            printf("Packet %d: Timeout waiting for echo\n", i);
        }
        
        usleep(100000); // 100ms delay between packets
    }
    
    close(sockfd);
    printf("\nTest complete: %d/%d packets received\n", received, num_packets);
    return (received == num_packets) ? 0 : 1;
}
'''
				test_script = '/tmp/test_echo_client.c'
				try:
					with open(test_script, 'wb') as f:
						f.write(test_client_code.encode('utf-8'))
				except Exception as e:
					# print(f"Error: Could not write {test_script}: {e}")
					sys.exit(1)
			else:
				# For Linux/minikraft, use the actual test_echo_server.c file from repo
				# Don't use embedded server code - use the client test file
				original_test_script = test_script  # This is 'test_echo_server.c' from @test_echo_server.c
				if not os.path.isabs(original_test_script):
					# If relative path, resolve relative to current working directory
					test_script = os.path.abspath(original_test_script)
				else:
					test_script = original_test_script
				
				# Verify the test file exists
				if not os.path.isfile(test_script):
					print(f"ERROR: Test script not found: {test_script}")
					print(f"       Looking for: {original_test_script}")
					sys.exit(1)
		else:
			# Resolve test script path
			if not os.path.isabs(test_script):
				# If relative path, resolve relative to current working directory
				test_script = os.path.abspath(test_script)
			
			if not os.path.isfile(test_script):
				# print(f"Error: Test script not found: {test_script}")
				sys.exit(1)
		
		# If using Unikraft, QEMU is already running in background
		# Just run the test script
		if use_unikraft:
			# print("=" * 50)
			# print("Running test script with Unikraft")
			# print("=" * 50)
			# print(f"Test script: {test_script}")
			# if test_script_args:
				# print(f"Arguments: {' '.join(test_script_args)}")
			# print("=" * 50)
			# print()
			
			# Check if test script is a C file - compile it if needed
			test_executable = test_script
			compilation_failed = False
			if test_script.endswith('.c'):
				# Compile the C file
				test_executable = test_script[:-2]  # Remove .c extension
				if not os.path.isfile(test_executable) or os.path.getmtime(test_script) > os.path.getmtime(test_executable):
					print(f"Compiling {test_script}...")
					compile_cmd = ['gcc', '-o', test_executable, test_script, '-Wall', '-Wextra', '-Ofast', '-flto', '-march=native', '-fno-plt']
					try:
						result = subprocess.run(compile_cmd, capture_output=True, text=True, check=False)
						# Check if compilation failed (not just warnings)
						if result.returncode != 0:
							# Check if output contains actual errors (not just warnings)
							combined = (result.stderr + result.stdout).lower()
							has_error = any(kw in combined for kw in ['error:', 'fatal error:', 'undefined reference', 'cannot find'])
							has_warning = any(kw in combined for kw in ['warning:', 'warning '])
							
							# Print compilation output for debugging
							if result.stdout:
								print(result.stdout)
							if result.stderr:
								print(result.stderr, file=sys.stderr)
							
							# Only fail on actual errors, not warnings
							if has_error and not has_warning:
								# Real error - fail
								print(f"Error: Failed to compile {test_script}")
								compilation_failed = True
							elif has_warning:
								# Warnings are OK - continue
								print(f"Compiled with warnings (continuing): {test_executable}")
							else:
								# Unknown non-zero exit - be safe and continue
								print(f"Compilation returned non-zero but no clear error (continuing): {test_executable}")
						else:
							print(f"Compiled successfully: {test_executable}")
					except Exception as e:
						print(f"Error during compilation: {e}")
						compilation_failed = True
				else:
					print(f"Using existing compiled binary: {test_executable}")
				# else:
					# print(f"Using existing compiled binary: {test_executable}")
			
			# Verify test script exists
			if not os.path.isfile(test_script):
				print(f"Error: Test script not found: {test_script}")
				sys.exit(1)
			
			# Wait for Unikraft to start and show initial output
			if not compilation_failed:
				# Verify Unikraft is running and get machine name
				kraft_path = shutil.which('kraft')
				unikraft_running = False
				unikernel_name = None
				
				if kraft_path:
					for i in range(10):  # Check for up to 10 seconds
						ps_result = subprocess.run([kraft_path, 'ps'], 
						                         capture_output=True, text=True, check=False)
						if ps_result.returncode == 0 and ps_result.stdout:
							lines = ps_result.stdout.strip().split('\n')
							if len(lines) > 1:  # Has at least one running unikernel
								# Get the name of the first running unikernel
								parts = lines[1].split()
								if parts:
									unikernel_name = parts[0]
									unikraft_running = True
									print(f"Found running Unikraft unikernel: {unikernel_name}")
									break
						time.sleep(1)
				
				if not unikraft_running:
					print("Warning: Unikraft unikernel does not appear to be running")
					print("         Check with: kraft ps")
					print("         Continuing anyway...")
				else:
					# Wait a bit more for Unikraft to fully initialize
					time.sleep(3)
					
					# Get Unikraft output using kraft logs
					if kraft_path and unikernel_name:
						try:
							print(f"\n--- Unikraft output (kraft logs {unikernel_name}) ---")
							logs_result = subprocess.run([kraft_path, 'logs', unikernel_name],
							                           capture_output=True, text=True, check=False, timeout=5)
							if logs_result.returncode == 0:
								if logs_result.stdout:
									print(logs_result.stdout, end='')
								if logs_result.stderr:
									print(logs_result.stderr, end='', file=sys.stderr)
							else:
								print(f"Could not get logs (exit code {logs_result.returncode})")
							print("--- End Unikraft output ---\n")
						except Exception as e:
							print(f"Error getting Unikraft logs: {e}")
					
					# Also try reading from log file (in case kraft wrote there)
					unikraft_stdout_log = '/tmp/unikraft_stdout.log'
					unikraft_stderr_log = '/tmp/unikraft_stderr.log'
					if os.path.exists(unikraft_stdout_log):
						try:
							with open(unikraft_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
								output = f.read()
								if output.strip():
									print("\n--- Kraft command output (from log file) ---")
									print(output, end='')
									print("--- End Kraft command output ---\n")
						except:
							pass
					if os.path.exists(unikraft_stderr_log):
						try:
							with open(unikraft_stderr_log, 'r', encoding='utf-8', errors='replace') as f:
								output = f.read()
								if output.strip():
									print("\n--- Kraft command errors (from log file) ---")
									print(output, end='', file=sys.stderr)
									print("--- End Kraft command errors ---\n")
						except:
							pass
			
			# Run the test script
			if not compilation_failed:  # Only run if compilation succeeded (or not needed)
				try:
					if test_script.endswith('.c'):
						# Run compiled C binary
						test_cmd = [test_executable] + test_script_args
					elif test_script.endswith('.py'):
						# Run Python script
						test_cmd = ['python3', test_script] + test_script_args
					else:
						# Regular script file (shell, etc.)
						# Make script executable if needed
						os.chmod(test_script, os.stat(test_script).st_mode | 0o111)
						test_cmd = [test_script] + test_script_args
					
					# Print test command for debugging
					print(f"\nRunning test: {' '.join(test_cmd)}")
					print("=" * 60)
					
					result = subprocess.run(test_cmd, check=False)
					exit_code = result.returncode
					
					print("=" * 60)
					print(f"Test completed with exit code: {exit_code}\n")
					
					# Show Unikraft output after test from log files
					unikraft_stdout_log = '/tmp/unikraft_stdout.log'
					unikraft_stderr_log = '/tmp/unikraft_stderr.log'
					
					print(f"\n--- Unikraft output after test ---")
					if os.path.exists(unikraft_stdout_log):
						try:
							with open(unikraft_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
								output = f.read()
								if output.strip():
									print(output, end='')
						except Exception as e:
							print(f"Error reading stdout log: {e}")
					if os.path.exists(unikraft_stderr_log):
						try:
							with open(unikraft_stderr_log, 'r', encoding='utf-8', errors='replace') as f:
								errors = f.read()
								if errors.strip():
									print(errors, end='', file=sys.stderr)
						except Exception as e:
							print(f"Error reading stderr log: {e}")
					print("--- End Unikraft output ---\n")
					
					print(f"Log files location:")
					print(f"  stdout: {unikraft_stdout_log}")
					print(f"  stderr: {unikraft_stderr_log}\n")
				except Exception as e:
					# print(f"Error running test script: {e}")
					exit_code = 1
			
			# Cleanup: terminate QEMU process running Unikraft
			# print("\nCleaning up Unikraft/QEMU...")
			try:
				# Try to read PID from file (stored when QEMU was started)
				unikraft_pid_file = '/tmp/mklinux_unikraft.pid'
				if os.path.exists(unikraft_pid_file):
					try:
						with open(unikraft_pid_file, 'r') as f:
							pid = int(f.read().strip())
						try:
							os.kill(pid, signal.SIGTERM)
							# Wait a bit for graceful shutdown
							time.sleep(1)
							# If still running, force kill
							try:
								os.kill(pid, 0)  # Check if still exists
								os.kill(pid, signal.SIGKILL)
							except ProcessLookupError:
								pass  # Already terminated
							# print(f"  Terminated QEMU process (PID: {pid})")
						except ProcessLookupError:
							pass
						except:
							pass
						os.remove(unikraft_pid_file)
					except:
						pass
				
				# Also try to kill any QEMU processes running the Unikraft binary
				# This is a fallback in case PID file wasn't created
				try:
					subprocess.run(['pkill', '-f', 'unikraft-echo-server_qemu-x86_64'],
					             capture_output=True, check=False)
				except:
					pass
			except Exception as e:
				# print(f"  Note: Could not clean up Unikraft/QEMU: {e}")
				pass
			sys.exit(exit_code)
		
		# Regular Linux kernel mode - run QEMU in background
		# (test_script is already resolved and checked above)
		# print("=" * 50)
		# print("Starting QEMU (background)")
		# print("=" * 50)
		# print("Command:", ' '.join(cmd))
		# if use_minikraft:
			# print(f"\nNote: Minikraft echo server listens on port {guest_port}")
		# if use_tap:
			# print("      TAP networking enabled")
			# print(f"      TAP interface: {tap_interface}")
			# print(f"      Guest IP: 192.168.100.2")
			# Verify TAP is actually in the command
			# cmd_str = ' '.join(cmd)
			# if 'tap,id=mynet0' in cmd_str:
				# print("      ✓ TAP netdev confirmed in QEMU command")
				# Extract the TAP netdev line for verification
				# for i, arg in enumerate(cmd):
					# if arg == '-netdev' and i + 1 < len(cmd):
						# print(f"      TAP config: {cmd[i+1]}")
			# else:
				# print("      ⚠ WARNING: TAP netdev not found in QEMU command!")
				# print(f"      Command: {cmd_str}")
		# else:
			# print("      User-mode networking is enabled")
			# print(f"      UDP port forwarding: host:{guest_port} -> guest:{guest_port}")
		# print("=" * 50)
		# print()
		
		# For minikraft with -nographic, we need to explicitly configure serial console
		# Remove any existing serial configuration
		if '-serial' in cmd:
			serial_idx = cmd.index('-serial')
			if serial_idx + 1 < len(cmd):
				cmd.pop(serial_idx)  # Remove '-serial'
				cmd.pop(serial_idx)  # Remove the argument
		
		# Configure serial console to write to a file
		# Since QEMU runs with sudo, we need to create the file with sudo first
		if use_minikraft:
			serial_log = '/tmp/qemu_serial.log'
		else:
			serial_log = '/tmp/qemu_stdout.log'
		
		# Create the log file with sudo so QEMU (running as root) can write to it
		try:
			# Remove old file
			if os.path.exists(serial_log):
				subprocess.run(['sudo', 'rm', '-f', serial_log], check=False)
			# Create file with sudo
			subprocess.run(['sudo', 'touch', serial_log], check=True)
			# Make it readable by user
			subprocess.run(['sudo', 'chmod', '644', serial_log], check=True)
			# Use -serial file: instead of chardev to avoid permission issues
			cmd.extend(['-serial', f'file:{serial_log}'])
		except Exception as e:
			# print(f"Warning: Could not create serial log file: {e}")
			# Fall back to stdout (but this may conflict with our redirection)
			cmd.extend(['-serial', 'stdio'])
		
		# Start QEMU in background
		# Set up log files
		if use_minikraft:
			# For minikraft, serial output goes to the file we configured with -serial file:
			qemu_stdout_log = '/tmp/qemu_serial.log'
		else:
			# For Linux, serial output also goes to file
			qemu_stdout_log = '/tmp/qemu_stdout.log'
		qemu_stderr_log = '/tmp/qemu_stderr.log'
		
		# Clear old log files (except serial log which we just created with sudo)
		for log_file in [qemu_stderr_log]:
			if os.path.exists(log_file):
				try:
					os.remove(log_file)
				except:
					pass
		
		# QEMU writes directly to the serial log file via -serial file:
		# So we don't need to open it for writing - QEMU handles it
		stdout_file = None
		stderr_file = open(qemu_stderr_log, 'w')
		
		# Print the actual command being run for debugging
		verbose = '--verbose' in sys.argv
		if verbose:
			print(f"DEBUG: Starting QEMU with command:")
			print(f"  {' '.join(cmd)}")
			print(f"DEBUG: Log files: stdout={qemu_stdout_log}, stderr={qemu_stderr_log}")
			if use_minikraft:
				print(f"DEBUG: Kernel path: {kernel}")
				if not os.path.exists(kernel):
					print(f"ERROR: Kernel image not found: {kernel}")
					sys.exit(1)
		
		# Check if sudo is needed and if passwordless sudo is configured
		if use_sudo and 'sudo' in cmd[0]:
			# Test if passwordless sudo works
			test_sudo = subprocess.run(['sudo', '-n', 'true'], 
			                          capture_output=True, check=False)
			if test_sudo.returncode != 0:
				# print("⚠ ERROR: Passwordless sudo is required for TAP networking!")
				# print("   QEMU needs sudo to access the TAP interface, but sudo is asking for a password.")
				# print("   Solutions:")
				# print("   1. Configure passwordless sudo:")
				# print("      sudo visudo")
				# print(f"      Add line: your_username ALL=(ALL) NOPASSWD: {QEMU_BIN}")
				# print("   2. Or run the script with sudo (but this may cause other permission issues)")
				# print("   3. Or use user-mode networking instead (remove --tap option)")
				if stdout_file:
					stdout_file.close()
				stderr_file.close()
				sys.exit(1)
		
		try:
			# For minikraft, stdout goes to chardev file, so pass None
			proc = subprocess.Popen(cmd, stdout=stdout_file, stderr=stderr_file)
		except Exception as e:
			if stdout_file:
				stdout_file.close()
			stderr_file.close()
			print(f"ERROR: Failed to start QEMU: {e}")
			print(f"Command: {' '.join(cmd)}")
			sys.exit(1)
		
		# Immediately set up ARP table for TAP networking (MAC is hardcoded in QEMU command)
		if use_tap and use_minikraft:
			# The MAC address is hardcoded as 52:54:00:12:34:56 in the QEMU command
			# Set up ARP table immediately so host can send packets to guest
			guest_mac = "52:54:00:12:34:56"
			guest_ip = "192.168.100.2"
			# print(f"\n[ARP Setup] Setting up ARP table for guest immediately...")
			# print(f"  Guest IP: {guest_ip}")
			# print(f"  Guest MAC: {guest_mac}")
			try:
				# Remove any existing entry first (including FAILED/INCOMPLETE ones)
				subprocess.run(['sudo', 'ip', 'neigh', 'del', guest_ip, 'dev', tap_interface], 
				              capture_output=True, check=False)
				time.sleep(0.3)
				# Add new entry with PERMANENT flag to ensure it sticks
				result = subprocess.run(['sudo', 'ip', 'neigh', 'add', guest_ip, 
				                        'lladdr', guest_mac, 'dev', tap_interface, 'nud', 'permanent'],
				                       capture_output=True, text=True, check=False)
				if result.returncode == 0:
					# print(f"  ✓ ARP entry added (permanent): {guest_ip} -> {guest_mac}")
					# Verify it was added
					time.sleep(0.3)
					verify_arp = subprocess.run(['ip', 'neigh', 'show', 'dev', tap_interface], 
					                          capture_output=True, text=True, check=False)
					# if guest_ip in verify_arp.stdout:
					# 	for line in verify_arp.stdout.split('\n'):
					# 		if guest_ip in line:
								# print(f"  Verified: {line.strip()}")
								# Check if it's REACHABLE or PERMANENT
								# if 'REACHABLE' in line or 'PERMANENT' in line or 'STALE' in line:
									# print(f"  ✓ ARP entry is active")
								# elif 'FAILED' in line or 'INCOMPLETE' in line:
									# print(f"  ⚠ WARNING: ARP entry is not active: {line.strip()}")
								# break
					# else:
						# print(f"  ⚠ WARNING: ARP entry not found in ARP table!")
						# print(f"    Current ARP table:")
						# print(verify_arp.stdout)
				# else:
					# print(f"  ⚠ Failed to add ARP entry: {result.stderr.strip()}")
					# print(f"    Try manually: sudo ip neigh add {guest_ip} lladdr {guest_mac} dev {tap_interface} nud permanent")
			except Exception as e:
				# print(f"  ⚠ Could not add ARP entry: {e}")
				# print(f"    Try manually: sudo ip neigh add {guest_ip} lladdr {guest_mac} dev {tap_interface} nud permanent")
				pass
			# Also ensure routing is set up - add route if needed
			try:
				# Check if route exists
				route_check = subprocess.run(['ip', 'route', 'show', 'dev', tap_interface], 
				                             capture_output=True, text=True, check=False)
				if '192.168.100.0/24' not in route_check.stdout and '192.168.100.2' not in route_check.stdout:
					# Add route to guest network
					route_result = subprocess.run(['sudo', 'ip', 'route', 'add', '192.168.100.0/24', 
					                              'dev', tap_interface],
					                             capture_output=True, text=True, check=False)
					# if route_result.returncode == 0:
						# print(f"  ✓ Added route to 192.168.100.0/24 via {tap_interface}")
					# else:
						# Route might already exist via another interface, that's OK
						# if 'File exists' not in route_result.stderr:
							# print(f"  Note: Could not add route (may already exist): {route_result.stderr.strip()}")
			except Exception as e:
				# print(f"  Note: Could not check/add route: {e}")
				pass			
			# print("")
		
		def cleanup_qemu():
			"""Terminate QEMU process and clean up TAP interface"""
			if stdout_file:
				stdout_file.close()
			stderr_file.close()
			# print("\nTerminating QEMU...")
			if proc.poll() is None:
				proc.terminate()
				try:
					proc.wait(timeout=5)
				except subprocess.TimeoutExpired:
					# print("QEMU didn't terminate gracefully, killing...")
					proc.kill()
					proc.wait()
			
			# Clean up TAP interface if using TAP networking
			if use_tap:
				# print(f"Cleaning up TAP interface {tap_interface}...")
				try:
					# Bring interface down to release resources
					subprocess.run(['sudo', 'ip', 'link', 'set', tap_interface, 'down'], 
					             check=False, timeout=2)
					time.sleep(0.2)
					# print(f"✓ TAP interface {tap_interface} cleaned up")
				except Exception as e:
					# print(f"Note: Could not clean up TAP interface (this is usually OK): {e}")
					pass
		def signal_handler(sig, frame):
			"""Handle Ctrl+C by terminating QEMU and exiting"""
			cleanup_qemu()
			sys.exit(0)
		
		signal.signal(signal.SIGINT, signal_handler)
		signal.signal(signal.SIGTERM, signal_handler)
		
		# Check immediately if QEMU started successfully
		time.sleep(1)
		
		# Flush log files to ensure we can read them
		try:
			if stdout_file:
				stdout_file.flush()
			stderr_file.flush()
		except:
			pass
		
		# Check if QEMU process is running
		if proc.poll() is not None:
			# QEMU exited immediately - read log files to see why
			if stdout_file:
				stdout_file.close()
			stderr_file.close()
			stdout_output = ""
			stderr_output = ""
			try:
				with open(qemu_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
					stdout_output = f.read()
			except Exception as e:
				if verbose:
					print(f"DEBUG: Could not read stdout log {qemu_stdout_log}: {e}")
			try:
				with open(qemu_stderr_log, 'r', encoding='utf-8', errors='replace') as f:
					stderr_output = f.read()
			except Exception as e:
				if verbose:
					print(f"DEBUG: Could not read stderr log {qemu_stderr_log}: {e}")
			
			print("ERROR: QEMU exited immediately!")
			print(f"Exit code: {proc.returncode}")
			if stdout_output:
				print("QEMU stdout (console) output:")
				print(stdout_output)
			if stderr_output:
				print("QEMU stderr output:")
				print(stderr_output)
			if not stdout_output and not stderr_output:
				print("No output captured in log files.")
			print("\nTroubleshooting:")
			if use_minikraft:
				print(f"1. Check if minikraft image exists: {kernel}")
				if not os.path.exists(kernel):
					print(f"   ERROR: Kernel image not found at {kernel}")
				else:
					print(f"   Kernel image exists: {os.path.getsize(kernel)} bytes")
			else:
				print("1. Check if kernel and initrd exist")
			print("2. Verify sudo permissions (passwordless sudo may be required)")
			if use_tap:
				print(f"3. Check TAP interface permissions: ls -l /dev/net/tun")
				print(f"4. Verify TAP interface exists: ip link show {tap_interface}")
				print(f"5. Try: sudo chmod 666 /dev/net/tun (if using /dev/net/tun)")
			print(f"6. Try running QEMU manually:")
			print(f"   {' '.join(cmd)}")
			sys.exit(1)
		
		# Wait for QEMU to boot (give it a few seconds)
		# The echo server starts as /init, so it should be ready once kernel boots
		# Minikraft may need more time to initialize networking
		wait_time = 10 if use_minikraft else 8
		# print(f"Waiting for QEMU to boot and echo server to start...")
		# if use_minikraft:
			# print("      (Minikraft may need extra time to initialize networking)")
		
		# Check if QEMU is actually running
		if proc.poll() is not None:
			print(f"ERROR: QEMU process exited! Exit code: {proc.returncode}")
			# Read error logs
			try:
				if stdout_file:
					stdout_file.flush()
				stderr_file.flush()
				with open(qemu_stderr_log, 'r', encoding='utf-8', errors='replace') as f:
					errors = f.read()
				if errors:
					print("QEMU stderr:")
					print(errors)
				with open(qemu_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
					stdout_errors = f.read()
				if stdout_errors:
					print("QEMU stdout:")
					print(stdout_errors)
			except Exception as e:
				if verbose:
					print(f"DEBUG: Could not read error logs: {e}")
			sys.exit(1)
		
		# Check TAP carrier status after QEMU starts (for TAP networking)
		if use_tap:
			time.sleep(3)  # Give QEMU more time to connect
			try:
				check_tap_cmd = ['ip', 'link', 'show', tap_interface]
				tap_result = subprocess.run(check_tap_cmd, capture_output=True, text=True, check=False)
				
				# Check if QEMU is actually running first
				# if proc.poll() is not None:
					# print(f"⚠ ERROR: QEMU process exited! Exit code: {proc.returncode}")
					# Error handling continues below
				# else:
				# QEMU is running - check TAP status
				if 'NO-CARRIER' in tap_result.stdout:
					# NO-CARRIER on TAP interfaces is often normal and doesn't prevent functionality
					# TAP interfaces don't have a physical carrier signal like real network interfaces
					# What matters is that QEMU can read/write to the interface
					# print(f"NOTE: TAP interface '{tap_interface}' shows NO-CARRIER (this is normal for TAP interfaces)")
					# print(f"      TAP interfaces don't have a physical carrier signal")
					# print(f"      As long as QEMU is running, networking should work")
					pass
				elif 'state DOWN' in tap_result.stdout:
					# Interface is DOWN - this is more concerning
					# print(f"⚠ WARNING: TAP interface '{tap_interface}' is DOWN")
					# print(f"           Trying to bring it up...")
					subprocess.run(['sudo', 'ip', 'link', 'set', tap_interface, 'up'], check=False)
					subprocess.run(['sudo', 'ip', 'link', 'set', tap_interface, 'promisc', 'on'], check=False)
					time.sleep(1)
					# Recheck
					tap_result = subprocess.run(check_tap_cmd, capture_output=True, text=True, check=False)
					# if 'state UP' in tap_result.stdout:
						# print(f"           ✓ Interface is now UP")
					# else:
						# print(f"           ⚠ Still DOWN - but QEMU may still work")
				# elif 'state UP' in tap_result.stdout:
					# if 'NO-CARRIER' not in tap_result.stdout:
						# print(f"✓ TAP interface '{tap_interface}' is UP with carrier")
					# else:
						# print(f"✓ TAP interface '{tap_interface}' is UP (NO-CARRIER is normal for TAP)")
				
				# Check for actual QEMU errors (more important than carrier status)
				try:
					with open(qemu_stderr_log, 'r', encoding='utf-8', errors='replace') as f:
						errors = f.read()
					# if errors and ('tap' in errors.lower() or 'permission' in errors.lower() or 'tun' in errors.lower() or 'denied' in errors.lower()):
						# print(f"⚠ QEMU errors related to TAP:")
						# for line in errors.split('\n'):
							# if 'tap' in line.lower() or 'permission' in line.lower() or 'tun' in line.lower() or 'denied' in line.lower():
								# print(f"   {line}")
						# print(f"   If you see permission errors, try: sudo chmod 666 /dev/net/tun")
				except:
					pass
			except Exception as e:
				# If we can't check, that's okay - just continue
				# print(f"NOTE: Could not check TAP interface status: {e}")
				# print(f"      Continuing anyway - QEMU is running")
				pass
		
		for i in range(wait_time):
			time.sleep(1)
			if proc.poll() is not None:
				# QEMU exited during boot - read log files
				stdout_file.close()
				stderr_file.close()
				stdout_output = ""
				stderr_output = ""
				try:
					with open(qemu_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
						stdout_output = f.read()
					with open(qemu_stderr_log, 'r', encoding='utf-8', errors='replace') as f:
						stderr_output = f.read()
				except:
					pass
				# print(f"\nError: QEMU exited after {i+1} seconds!")
				# if stdout_output:
					# print("QEMU console output:")
					# print(stdout_output[-1000:])  # Last 1000 chars
				# if stderr_output:
					# print("QEMU error output:")
					# print(stderr_output[-1000:])  # Last 1000 chars
				sys.exit(1)
		
		# Check console output to see if minikraft started successfully
		if use_minikraft:
			# Flush log files to ensure we have latest output
			try:
				if stdout_file:
					stdout_file.flush()
				stderr_file.flush()
			except:
				pass
			
			# Check for QEMU errors first
			try:
				with open(qemu_stderr_log, 'r', encoding='utf-8', errors='replace') as f:
					qemu_errors = f.read()
				# if qemu_errors:
					# print("QEMU stderr output:")
					# print(qemu_errors[-500:])  # Last 500 chars
					# if 'tap' in qemu_errors.lower() or 'permission' in qemu_errors.lower() or 'denied' in qemu_errors.lower():
						# print("\n⚠ QEMU error suggests TAP interface access problem")
						# print("   Try: sudo chmod 666 /dev/net/tun")
						# print("   Or ensure QEMU is running with proper permissions")
			except:
				pass
			
			try:
				with open(qemu_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
					console_output = f.read()
				# For minikraft, console output is in qemu_stdout_log
				
				if "Echo Server running on port" in console_output:
					# print("✓ Minikraft echo server is running!")
					
					# Extract MAC address from console output (try multiple methods)
					mac_addr = None
					lines = console_output.split('\n')
					
					# Method 1: Look for MAC before "IMPORTANT: QEMU/TAP" line
					for i, line in enumerate(lines):
						if "IMPORTANT: QEMU/TAP" in line and i > 0:
							mac_line = lines[i-1].strip()
							if ':' in mac_line and len(mac_line) == 17:
								mac_addr = mac_line
								break
					
					# Method 2: Search for MAC address pattern anywhere (xx:xx:xx:xx:xx:xx)
					if not mac_addr:
						import re
						for line in lines:
							mac_match = re.search(r'\b([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}\b', line, re.IGNORECASE)
							if mac_match:
								potential_mac = mac_match.group(0)
								# QEMU MAC addresses typically start with 52:54:00
								if potential_mac.startswith('52:54:00') or ':' in potential_mac:
									mac_addr = potential_mac
									break
					
					# Method 3: Try to get MAC from QEMU's network device info or console output
					if not mac_addr:
						try:
							import re
							# Search console output more thoroughly for any MAC address
							# Look for any MAC address pattern in the console
							all_macs = re.findall(r'\b([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}\b', console_output, re.IGNORECASE)
							# print(f"  Found {len(all_macs)} potential MAC addresses in console output")
							for potential_mac in all_macs:
								# QEMU MACs typically start with 52:54:00
								if potential_mac.startswith('52:54:00'):
									mac_addr = potential_mac
									# print(f"  Using MAC: {mac_addr} (starts with 52:54:00)")
									break
							# If no 52:54:00 MAC found, use the first one we found
							if not mac_addr and all_macs:
								mac_addr = all_macs[0]
								# print(f"  Using first MAC found: {mac_addr}")
						except Exception as e:
							# print(f"  Could not search for MAC: {e}")
							pass
					if mac_addr:
						# print(f"  Guest MAC address: {mac_addr}")
						# Try to automatically add ARP entry
						# print("  Attempting to add ARP entry automatically...")
						try:
							# Remove any existing entry first (including FAILED/INCOMPLETE ones)
							subprocess.run(['sudo', 'ip', 'neigh', 'del', '192.168.100.2', 'dev', tap_interface], 
							              capture_output=True, check=False)
							time.sleep(0.5)  # Small delay
							# Add new entry
							result = subprocess.run(['sudo', 'ip', 'neigh', 'add', '192.168.100.2', 
							                        'lladdr', mac_addr, 'dev', tap_interface],
							                       capture_output=True, text=True, check=False)
							if result.returncode == 0:
								# print(f"  ✓ ARP entry added successfully")
								# print(f"  You should now be able to ping 192.168.100.2")
								# Verify it was added
								time.sleep(0.5)
								verify_arp = subprocess.run(['ip', 'neigh', 'show', 'dev', tap_interface], 
								                          capture_output=True, text=True, check=False)
								if '192.168.100.2' in verify_arp.stdout:
									for line in verify_arp.stdout.split('\n'):
										if '192.168.100.2' in line:
											# print(f"  Verified ARP entry: {line.strip()}")
											break
							# else:
								# print(f"  ⚠ Failed to add ARP entry automatically: {result.stderr.strip()}")
								# print(f"    Try manually: sudo ip neigh add 192.168.100.2 lladdr {mac_addr} dev {tap_interface}")
						except Exception as e:
							# print(f"  ⚠ Could not add ARP entry automatically: {e}")
							# print(f"    Try manually: sudo ip neigh add 192.168.100.2 lladdr {mac_addr} dev {tap_interface}")
							pass
					else:
						# print("  ⚠ Could not extract MAC address from console output")
						# print("    Using default MAC from QEMU configuration: 52:54:00:12:34:56")
						mac_addr = "52:54:00:12:34:56"  # Use the MAC we set in QEMU command
					
					# Always try to set up ARP table with the known MAC address
					if not mac_addr:
						mac_addr = "52:54:00:12:34:56"  # Fallback to QEMU default
					
					# Set up ARP table immediately with the known MAC
					# print(f"  Setting up ARP table for guest IP 192.168.100.2 with MAC {mac_addr}...")
					try:
						# Remove any existing entry first
						subprocess.run(['sudo', 'ip', 'neigh', 'del', '192.168.100.2', 'dev', tap_interface], 
						              capture_output=True, check=False)
						time.sleep(0.2)
						# Add new entry
						result = subprocess.run(['sudo', 'ip', 'neigh', 'add', '192.168.100.2', 
						                        'lladdr', mac_addr, 'dev', tap_interface],
						                       capture_output=True, text=True, check=False)
						# if result.returncode == 0:
							# print(f"  ✓ ARP entry added: 192.168.100.2 -> {mac_addr}")
						# else:
							# print(f"  ⚠ Failed to add ARP entry: {result.stderr.strip()}")
							# print(f"    Try manually: sudo ip neigh add 192.168.100.2 lladdr {mac_addr} dev {tap_interface}")
					except Exception as e:
						# print(f"  ⚠ Could not add ARP entry: {e}")
						# print(f"    Try manually: sudo ip neigh add 192.168.100.2 lladdr {mac_addr} dev {tap_interface}")
						# print("  Attempting to add ARP entry with default MAC...")
						try:
							# Remove any existing entry first
							subprocess.run(['sudo', 'ip', 'neigh', 'del', '192.168.100.2', 'dev', tap_interface], 
							              capture_output=True, check=False)
							time.sleep(0.5)
							# Add new entry
							result = subprocess.run(['sudo', 'ip', 'neigh', 'add', '192.168.100.2', 
							                        'lladdr', mac_addr, 'dev', tap_interface],
							                       capture_output=True, text=True, check=False)
							# if result.returncode == 0:
								# print(f"  ✓ ARP entry added with default MAC")
							# else:
								# print(f"  ⚠ Failed to add ARP entry: {result.stderr.strip()}")
						except Exception as e:
							# print(f"  ⚠ Could not add ARP entry: {e}")
							pass
					# Check for ARP activity
					# arp_messages = [line for line in lines if '[ARP]' in line]
					# if arp_messages:
						# print(f"  ARP handler is active ({len(arp_messages)} ARP messages seen)")
						# Show recent ARP messages
						# for msg in arp_messages[-3:]:
							# if msg.strip():
								# print(f"    {msg.strip()}")
					# else:
						# print("  ⚠ No ARP activity seen - ARP requests may not be reaching minikraft")
						# if mac_addr:
							# print("    But ARP entry has been added, so packets should work now")
						# else:
							# print("    Try manually adding ARP entry (see above)")
					
					# print(f"\n  Full console output: /tmp/qemu_stdout.log")
					# print("  To debug networking issues:")
					# print("    1. Check ARP table: ip neigh show dev tap0")
					# print("    2. Monitor ARP: sudo tcpdump -i tap0 -n 'arp'")
					# print("    3. Check if ARP requests are sent: sudo tcpdump -i tap0 -n 'arp' & ping -c 1 192.168.100.2")
				# elif "ERROR" in console_output or "Failed" in console_output:
					# print("⚠ Minikraft may have errors. Recent console output:")
					# Show last few lines
					# lines = console_output.split('\n')
					# for line in lines[-15:]:
					# 	if line.strip():
							# print(f"  {line}")
					# print(f"\n  Full console output: /tmp/qemu_stdout.log")
				# elif len(console_output.strip()) == 0:
					# print("⚠ No console output from minikraft - it may not have booted")
					# print("  Check if minikraft image exists and is valid")
				# else:
					# print("⚠ Could not confirm minikraft echo server started.")
					# print("  Recent console output:")
					# lines = console_output.split('\n')
					# for line in lines[-10:]:
					# 	if line.strip():
							# print(f"  {line}")
					# print(f"  Full console output: /tmp/qemu_stdout.log")
			except Exception as e:
				# print(f"⚠ Could not read console output: {e}")
				pass
		# Keep log files open until cleanup
		
		# For TAP networking, check ARP table and guest console output
		if use_tap:
			# Check Linux guest console output for network setup status
			if not use_minikraft:
				# print("Checking Linux guest console output for network setup...")
				try:
					with open(qemu_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
						console_output = f.read()
					
					# Look for network setup messages (may be mixed with kernel messages)
					import re
					network_configured = False
					if "Setting up network interface" in console_output or "Found network interface" in console_output:
						if "Configured" in console_output and "192.168.100.2" in console_output:
							# print("✓ Guest network interface configured successfully")
							network_configured = True
							# Extract interface name if possible
							# match = re.search(r'Configured (\w+) with IP 192\.168\.100\.2', console_output)
							# if match:
								# print(f"  Interface: {match.group(1)}")
						# elif "WARNING" in console_output or "ERROR" in console_output:
							# Check for network-related errors
							# lines = console_output.split('\n')
							# network_errors = [line for line in lines if ('WARNING' in line or 'ERROR' in line) and 
							#                   ('network' in line.lower() or 'interface' in line.lower() or 'Failed to configure' in line)]
							# if network_errors:
								# print("⚠ Network setup warnings/errors in guest:")
								# for line in network_errors[-3:]:  # Show last 3 errors
								# 	if line.strip():
										# print(f"  {line}")
					
					# Check if echo server started (look for any echo server messages, even if mixed with kernel output)
					echo_server_running = False
					if "UDP Echo Server" in console_output or "Listening on" in console_output or "Echo server" in console_output.lower():
						# print("✓ Echo server is running in guest")
						echo_server_running = True
					elif "Executing /echo_server" in console_output or "Starting echo server" in console_output:
						# Echo server is starting
						# print("✓ Echo server is starting in guest")
						echo_server_running = True
					
					if not echo_server_running:
						# Try to find echo server messages even if mixed with kernel output
						lines = console_output.split('\n')
						for line in lines:
							if 'echo' in line.lower() and ('server' in line.lower() or 'listening' in line.lower() or 'binding' in line.lower()):
								# print(f"✓ Found echo server message: {line.strip()}")
								echo_server_running = True
								break
					
					# if not echo_server_running:
						# print("⚠ Could not confirm echo server started in guest console")
						# print("  (This is OK if network is configured - server may be running)")
					
					# Try to extract MAC address from guest if network was configured
					if "Configured" in console_output and "192.168.100.2" in console_output:
						# Try to get MAC address - we can read it from /sys/class/net/ethX/address in guest
						# But that requires /sys to be mounted. Instead, let's try to get it from QEMU
						# or use a workaround: try common QEMU MAC patterns
						# print("  Attempting to resolve ARP with manual MAC entry...")
						# QEMU virtio-net typically uses MAC starting with 52:54:00
						# We can try to get it from the TAP interface or use a default
						try:
							# Try to get MAC from TAP interface peer (if available)
							result = subprocess.run(['ip', 'link', 'show', tap_interface], 
							                       capture_output=True, text=True, check=False)
							# Look for MAC in output
							import re
							mac_match = re.search(r'link/ether ([0-9a-f]{2}:[0-9a-f]{2}:[0-9a-f]{2}:[0-9a-f]{2}:[0-9a-f]{2}:[0-9a-f]{2})', result.stdout, re.IGNORECASE)
							# if mac_match:
								# This is the TAP interface MAC, not the guest MAC
								# For TAP, the guest MAC might be different
								# Let's try to ping and see if ARP resolves, or use a workaround
								# pass
						except:
							pass
				except Exception as e:
					# print(f"⚠ Could not read guest console output: {e}")
					pass
			# Check ARP table for both minikraft and Linux
			# print("Checking ARP table for guest...")
			# arp_resolved = False
			# try:
			# 	# arp_check = subprocess.run(['ip', 'neigh', 'show', 'dev', tap_interface], 
			# 	#                           capture_output=True, text=True, check=False)
			# 	# if '192.168.100.2' in arp_check.stdout:
			# 		# Check if it's complete (not INCOMPLETE or FAILED)
			# 		# for line in arp_check.stdout.split('\n'):
			# 		# 	if '192.168.100.2' in line:
			# 		# 		if 'INCOMPLETE' not in line and 'FAILED' not in line:
			# 					# print("✓ ARP entry found and resolved for 192.168.100.2")
			# 					# print(f"  {line}")
			# 					# arp_resolved = True
			# 				# else:
			# 					# print(f"  ⚠ ARP entry exists but is not resolved: {line}")
			# 					# arp_resolved = False
			# 				# break
				
			# 	if not arp_resolved:
			# 		if use_minikraft:
			# 			# For minikraft, ARP entry should have been added manually above
			# 			# But let's verify it's there and try to refresh it
			# 			# print("⚠ ARP entry not resolved for minikraft")
			# 			# print("  Attempting to refresh ARP entry...")
			# 		else:
			# 			# print("⚠ No valid ARP entry for 192.168.100.2")
			# 			# print("  Attempting to resolve ARP by sending pings...")
					
			# 		# Try multiple pings to trigger ARP resolution
			# 		for ping_attempt in range(3):
			# 			try:
			# 				ping_result = subprocess.run(['ping', '-c', '1', '-W', '2', '192.168.100.2'], 
			# 				                            capture_output=True, text=True, timeout=5, check=False)
			# 				time.sleep(1)  # Wait for ARP to update
			# 				# Check ARP table again
			# 				arp_check2 = subprocess.run(['ip', 'neigh', 'show', 'dev', tap_interface], 
			# 				                           capture_output=True, text=True, check=False)
			# 				if '192.168.100.2' in arp_check2.stdout:
			# 					# Check if it's complete
			# 					for line in arp_check2.stdout.split('\n'):
			# 						if '192.168.100.2' in line:
			# 							if 'INCOMPLETE' not in line and 'FAILED' not in line:
			# 								# print(f"  ✓ ARP resolved after ping attempt {ping_attempt + 1}")
			# 								# print(f"    {line}")
			# 								arp_resolved = True
			# 								break
			# 					if arp_resolved:
			# 						break
			# 			except:
			# 				pass
					
			# 		# if not arp_resolved:
			# 			# print("  ⚠ ARP still not resolved after multiple attempts")
			# 			# if use_minikraft:
			# 				# print("     For minikraft, ensure ARP entry was added manually (check output above)")
			# 			# print("     Waiting additional time for network to stabilize...")
			# 			time.sleep(2)  # Give more time
			# except:
			# 	pass
			
			# Add extra delay to ensure echo server is ready and network is stable
			# print("Waiting for echo server to be ready and network to stabilize...")
			# Wait longer to ensure:
			# 1. Echo server has started and is listening
			# 2. ARP is fully resolved
			# 3. Network stack is ready
			
			# For minikraft, wait longer and verify echo server is running
			if use_minikraft:
				# Check if echo server is running
				echo_server_running = False
				network_device_started = False
				for wait_check in range(10):  # Wait up to 10 seconds
					try:
						with open(qemu_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
							console_output = f.read()
						
						# Check if network device started
						if "Network device started successfully" in console_output:
							network_device_started = True
						
						# Check if echo server is running
						if "Echo Server running on port" in console_output or "Echo server" in console_output.lower():
							echo_server_running = True
							# if network_device_started:
								# print("  ✓ Minikraft network device and echo server confirmed running")
							# else:
								# print("  ✓ Minikraft echo server confirmed running (network device status unknown)")
							break
					except:
						pass
					time.sleep(1)
				
				# if not echo_server_running:
					# print("  ⚠ Could not confirm echo server is running, but continuing...")
				# if not network_device_started:
					# print("  ⚠ Could not confirm network device started, but continuing...")
				
				# Additional wait for minikraft network stack and virtio-net to be fully ready
				# print("  Waiting for minikraft network stack and virtio-net device to be ready...")
				time.sleep(5)  # Extra time for minikraft - virtio-net needs time to initialize
				
				# Verify virtio-net is receiving packets by checking for any RX activity
				# print("  Checking if virtio-net device is receiving packets...")
				try:
					with open(qemu_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
						console_output = f.read()
					# Look for any indication that packets are being processed
					if "uk_netdev_rx_one" in console_output:
						# Check if we see any successful packet receives (NOT NULL)
						# if "pkt=NOT_NULL" in console_output:
							# print("  ✓ Virtio-net device has received packets")
						# else:
							# print("  ⚠ Virtio-net device is polling but not receiving packets (pkt=NULL)")
							# print("     This suggests packets aren't reaching minikraft from QEMU")
							# print("     Attempting to 'wake up' virtio-net by sending a test packet...")
							# Try sending a packet to trigger QEMU's packet forwarding
							try:
								wake_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
								wake_sock.settimeout(0.1)
								wake_sock.sendto(b'WAKE_UP_TEST', ('192.168.100.2', guest_port))
								wake_sock.close()
								time.sleep(1)  # Give minikraft time to process
								# Check console again
								# with open(qemu_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
								# 	console_output2 = f.read()
								# if "pkt=NOT_NULL" in console_output2:
									# print("  ✓ Virtio-net device received wake-up packet!")
								# else:
									# print("  ⚠ Still not receiving packets after wake-up")
									# print("     This is a known issue with minikraft + QEMU virtio-net")
									# print("     Possible solutions:")
									# print("     1. Restart QEMU (virtio-net may need reinitialization)")
									# print("     2. Check QEMU version (older versions may have virtio-net bugs)")
									# print("     3. Try using user-mode networking instead of TAP")
							except:
								pass
				except:
					pass
			else:
				time.sleep(2)  # Initial delay for Linux
			
			# Test if echo server is actually responding (for both Linux and minikraft)
			# print("Testing echo server connectivity...")
			# print(f"  Sending test packets to 192.168.100.2:{guest_port}")
			test_packets_sent = 0
			test_packets_received = 0
			for test_attempt in range(5):  # Try more times for minikraft
				try:
					test_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
					test_sock.settimeout(3.0)  # Longer timeout for minikraft
					test_msg = b'READY_TEST_' + str(test_attempt).encode()
					# print(f"  Attempt {test_attempt + 1}: Sending {len(test_msg)} bytes...")
					
					bytes_sent = test_sock.sendto(test_msg, ('192.168.100.2', guest_port))
					test_packets_sent += 1
					# print(f"    Sent {bytes_sent} bytes to 192.168.100.2:{guest_port}")
					
					# Try to receive echo
					try:
						data, addr = test_sock.recvfrom(1024)
						# print(f"    Received {len(data)} bytes from {addr}")
						if data == test_msg:
							test_packets_received += 1
							# print(f"  ✓ Echo server responded to test packet {test_attempt + 1}")
							break
						# else:
							# print(f"    ⚠ Echo mismatch: sent {len(test_msg)} bytes, received {len(data)} bytes")
					except socket.timeout:
						# print(f"    ⚠ Timeout waiting for echo (attempt {test_attempt + 1})")
						# if use_minikraft:
							# For minikraft, check if packets are being received
							# print(f"    Checking if minikraft received the packet...")
							# try:
								# Read console output after sending packet
								# time.sleep(0.5)  # Give minikraft time to process
								# with open(qemu_stdout_log, 'r', encoding='utf-8', errors='replace') as f:
								# 	console_output = f.read()
								# Look for any indication minikraft received a packet
								# lines = console_output.split('\n')
								# recent_lines = lines[-20:]  # Check last 20 lines
								# Look specifically for actual packet reception, not just RX_CHECK messages
								# packet_activity = [line for line in recent_lines if 
								#                   '[RX] *** PACKET RECEIVED ***' in line or
								#                   '[RX] Packet received' in line or
								#                   'Echoed' in line or 
								#                   ('received' in line.lower() and 'RX_CHECK' not in line)]
								# if packet_activity:
									# print(f"    ✓ Minikraft console shows PACKET RECEPTION:")
									# for line in packet_activity[-3:]:
									# 	if line.strip():
											# print(f"      {line.strip()}")
								# else:
									# print(f"    ⚠ No packet activity in minikraft console")
									# print(f"      This suggests packets are not reaching minikraft")
									# print(f"      Check:")
									# print(f"      1. ARP entry is correct: ip neigh show dev {tap_interface}")
									# print(f"      2. Routing is correct: ip route get 192.168.100.2")
									# print(f"      3. TAP interface is up: ip link show {tap_interface}")
							# except Exception as e:
								# print(f"    Could not check console: {e}")
						pass
					# except Exception as e:
						# print(f"    ⚠ Error receiving echo: {e}")
					
					test_sock.close()
					time.sleep(1.0)  # Longer delay between test attempts for minikraft
				except Exception as e:
					# print(f"    ⚠ Error sending test packet: {e}")
					pass
			
			if test_packets_received > 0:
				# print(f"✓ Echo server is ready and responding ({test_packets_received}/{test_packets_sent} test packets)")
				pass
			else:
				# print("⚠ Echo server did not respond to test packets")
				if use_minikraft:
					# print("  For minikraft, troubleshooting:")
					# print("    1. Check if ARP entry was added (see output above)")
					# Check ARP table
					# try:
						# arp_check = subprocess.run(['ip', 'neigh', 'show', 'dev', tap_interface], 
						#                           capture_output=True, text=True, check=False)
						# if '192.168.100.2' in arp_check.stdout:
							# print("    2. ARP entry exists:")
							# for line in arp_check.stdout.split('\n'):
							# 	if '192.168.100.2' in line:
									# print(f"       {line.strip()}")
						# else:
							# print("    2. ⚠ No ARP entry found - this is the problem!")
							# print("       Try to add manually with MAC from console output")
					# except:
					# 	pass
					# print("    3. Check echo server is running: cat /tmp/qemu_serial.log | grep -i echo")
					# print("    4. Try manual ping: ping -c 1 192.168.100.2")
					# print("    5. Monitor packets: sudo tcpdump -i tap0 -n 'udp port 8080'")
					# print("    6. Check if packets reach minikraft: watch console output while sending test packet")
					# Try to verify packets are being sent correctly
					# print("  Verifying packet routing...")
					# try:
						# Check routing table
						# route_check = subprocess.run(['ip', 'route', 'get', '192.168.100.2'], 
						#                             capture_output=True, text=True, check=False)
						# if '192.168.100.2' in route_check.stdout:
							# print(f"    Routing to 192.168.100.2: {route_check.stdout.strip()}")
						# else:
							# print(f"    ⚠ Could not find route to 192.168.100.2")
					# except:
					# 	pass
					# Try one more time with a longer timeout
					# print("  Retrying test packet with longer timeout...")
					time.sleep(1)
					try:
						test_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
						test_sock.settimeout(5.0)  # Longer timeout
						test_msg = b'READY_TEST_RETRY'
						test_sock.sendto(test_msg, ('192.168.100.2', guest_port))
						data, addr = test_sock.recvfrom(1024)
						if data == test_msg:
							# print("  ✓ Echo server responded on retry!")
							test_packets_received = 1
						test_sock.close()
					except:
						# print("  ⚠ Still no response on retry")
						pass
				# else:
					# print("  Waiting additional time...")
				if test_packets_received == 0:
					time.sleep(2)  # Wait more if not responding
		
		# Test connectivity to ensure the port is accessible (only for user-mode)
		if not use_tap:
			# print(f"Testing UDP port {guest_port} connectivity...")
			try:
				test_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
				test_sock.settimeout(1.0)
				# Send a test packet to see if the port is reachable
				test_sock.sendto(b'TEST', ('127.0.0.1', guest_port))
				test_sock.close()
				# print("Test packet sent successfully")
			except Exception as e:
				# print(f"Warning: Could not send test packet: {e}")
				pass
		
		# Run the test script
		# For user-mode networking: use 127.0.0.1:port (hostfwd forwards to guest)
		# For TAP networking: use 192.168.100.2:port (direct guest IP)
		# Port depends on whether we're using minikraft (8080) or Linux (8023)
		test_port = str(guest_port)
		
		if use_tap:
			test_host = '192.168.100.2'
			# print("=" * 50)
			# print("Running test script:", test_script)
			# print("Using TAP networking - connecting directly to guest IP")
			# if use_minikraft:
				# print(f"Guest IP: 192.168.100.2:{test_port} (Minikraft echo server)")
				# print("\nTroubleshooting if packets aren't received:")
				# print("1. Verify TAP interface is up: ip link show tap0")
				# print("2. Check routing: ip route | grep 192.168.100")
				# print("3. Test connectivity: ping -c 1 192.168.100.2")
				# print("4. Check QEMU console output for 'Echo Server running on port 8080'")
				# print("5. Monitor TAP interface: sudo tcpdump -i tap0 -n 'udp port 8080'")
			# else:
				# print(f"Guest IP: 192.168.100.2:{test_port} (Linux echo server)")
			# print("=" * 50)
			# print()
		else:
			test_host = '127.0.0.1'
			# print("=" * 50)
			# print("Running test script:", test_script)
			# print("Using user-mode networking - hostfwd may have UDP issues")
			# if use_minikraft:
				# print(f"QEMU should be forwarding UDP port {test_port} (host) -> {test_port} (guest)")
				# print(f"Minikraft echo server in guest should be listening on port {test_port}")
			# else:
				# print(f"QEMU should be forwarding UDP port {test_port} (host) -> {test_port} (guest)")
				# print(f"Echo server in guest should be listening on 0.0.0.0:{test_port}")
			# print()
			# print("WARNING: QEMU user-mode networking has known UDP forwarding issues.")
			# print("         If packets aren't received, try using --tap option instead.")
			# print("=" * 50)
			# print()
		
		# Check if test script is a C file - compile it if needed
		test_executable = test_script
		if test_script.endswith('.c'):
			# Verify source file exists
			if not os.path.isfile(test_script):
				print(f"ERROR: Test script source file not found: {test_script}")
				cleanup_qemu()
				sys.exit(1)
			
			# Compile the C file
			test_executable = test_script[:-2]  # Remove .c extension
			if not os.path.isfile(test_executable) or os.path.getmtime(test_script) > os.path.getmtime(test_executable):
				print(f"Compiling {test_script} to {test_executable}...")
				compile_cmd = ['gcc', '-o', test_executable, test_script, '-Wall', '-Wextra', '-Ofast', '-flto', '-march=native', '-fno-plt']
				try:
					result = subprocess.run(compile_cmd, capture_output=True, text=True, check=False)
					# Check if compilation failed (not just warnings)
					if result.returncode != 0:
						# Check if output contains actual errors (not just warnings)
						combined = (result.stderr + result.stdout).lower()
						has_error = any(kw in combined for kw in ['error:', 'fatal error:', 'undefined reference', 'cannot find'])
						has_warning = any(kw in combined for kw in ['warning:', 'warning '])
						
						# Only fail on actual errors, not warnings
						if has_error and not has_warning:
							# Real error - fail
							print(f"ERROR: Failed to compile {test_script}")
							if result.stderr:
								print(result.stderr, file=sys.stderr, end='')
							if result.stdout:
								print(result.stdout, file=sys.stdout, end='')
							cleanup_qemu()
							sys.exit(1)
						elif has_warning:
							# Warnings are OK - continue
							print(f"Compiled with warnings (continuing): {test_executable}")
							if result.stderr:
								print(result.stderr, file=sys.stderr, end='')
						else:
							# Unknown non-zero exit - be safe and continue
							print(f"Compilation returned non-zero but no clear error (continuing): {test_executable}")
							if result.stderr:
								print(result.stderr, file=sys.stderr, end='')
					else:
						print(f"Compiled successfully: {test_executable}")
				except Exception as e:
					print(f"ERROR: Exception during compilation: {e}")
					cleanup_qemu()
					sys.exit(1)
			else:
				print(f"Using existing compiled binary: {test_executable}")
		
		# Determine how to run the test
		if test_script.endswith('.c'):
			# Run compiled C binary with verbose flag to see what's happening
			# Add --verbose if not already present
			if '--verbose' not in test_script_args and '-v' not in test_script_args:
				test_cmd = [test_executable, test_host, test_port, '--verbose'] + test_script_args
			else:
				test_cmd = [test_executable, test_host, test_port] + test_script_args
		else:
			# Run Python script
			test_cmd = ['python3', test_script, test_host, test_port] + test_script_args
		
		# Before running test, verify connectivity and packet forwarding
		if use_tap:
			# print("Verifying connectivity to guest before running test...")
			try:
				# Send a single ping to verify ARP and routing are working
				ping_result = subprocess.run(['ping', '-c', '1', '-W', '1', '192.168.100.2'],
				                            capture_output=True, text=True, timeout=3, check=False)
				# if ping_result.returncode == 0:
					# print("  ✓ Ping successful - connectivity verified")
				# else:
					# print("  ⚠ Ping failed - this may indicate ARP/routing issues")
					# print("     ARP table entry should be set up, but ping failed")
					# print("     This might be OK if guest doesn't respond to ICMP")
					# print("     Test will proceed anyway...")
			except Exception as e:
				# print(f"  Note: Could not ping guest: {e}")
				# print("  Test will proceed anyway...")
				pass
			
			# Send a test UDP packet directly to verify packet forwarding
			# print("  Sending test UDP packet to verify packet forwarding...")
			try:
				import socket
				test_sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
				test_sock.settimeout(0.5)
				# Send a test packet to the echo port (use guest_port for minikraft)
				test_msg = b"TEST"
				test_port_to_use = guest_port if use_minikraft else 8023
				test_sock.sendto(test_msg, ('192.168.100.2', test_port_to_use))
				# print(f"  ✓ Test UDP packet sent to 192.168.100.2:{test_port_to_use}")
				# print("     IMPORTANT: Check guest console output NOW:")
				# print("     - Run: tail -f /tmp/qemu_serial.log | grep -E '(RX|RX_CHECK)'")
				# print("     - You should see '[RX_CHECK]' messages showing guest is checking for packets")
				# print("     - If packet is received, you'll see '[RX] *** PACKET RECEIVED ***'")
				# print("     - If you see '[RX_CHECK]' but no '[RX] *** PACKET RECEIVED ***',")
				# print("       then QEMU is NOT forwarding packets from TAP to guest virtio-net")
				time.sleep(1)  # Give guest time to process
				test_sock.close()
			except Exception as e:
				pass
				# print(f"  Note: Could not send test packet: {e}")
			# print()
		
		# Add a small delay before running the actual test to ensure network is stable
		# This helps prevent the first packet from being lost
		if use_minikraft:
			print("Waiting for network to stabilize before running test...")
			time.sleep(2)  # Give network stack time to process any pending packets
		
		# Print instructions for checking QEMU forwarding
		# if use_tap and use_minikraft:
			# print("=" * 50)
			# print("DIAGNOSTIC: Checking if QEMU is forwarding packets")
			# print("=" * 50)
			# print("To verify QEMU is forwarding packets from TAP to guest:")
			# print("1. Check guest console output: tail -f /tmp/qemu_serial.log")
			# print("   Look for '[RX_CHECK]' messages - these show when guest checks for packets")
			# print("   Look for '[RX] *** PACKET RECEIVED ***' - this means packet reached guest")
			# print("2. Check QEMU stderr: cat /tmp/qemu_stderr.log")
			# print("   Look for virtio-net related errors or warnings")
			# print("3. Monitor TAP interface: sudo tcpdump -i tap0 -n 'udp port 8080'")
			# print("   This confirms packets reach TAP (you already verified this)")
			# print("4. If packets reach TAP but guest doesn't see '[RX] *** PACKET RECEIVED ***':")
			# print("   - QEMU may not be forwarding packets to virtio-net")
			# print("   - Check if virtqueue has RX buffers available")
			# print("   - Check QEMU version/compatibility")
			# print("   - QEMU trace is enabled but /tmp/qemu_trace.log is empty")
			# print("     This suggests QEMU's virtio-net is not processing packets")
			# print("   - Try checking QEMU stderr for errors: cat /tmp/qemu_stderr.log")
			# print("   - Note: vhost=off is set (vhost=on can cause forwarding issues)")
			# print("=" * 50)
			# print()
		
		# Debug: Print what we're actually sending to
		# if use_tap and use_minikraft:
			# print(f"DEBUG: Test will send packets to: {test_host}:{test_port}")
			# print(f"DEBUG: Expected in minikraft console: IP src should be 192.168.100.1, dst should be 192.168.100.2")
			# print(f"DEBUG: If you see 10.0.2.2 or 127.0.0.1 in minikraft console, there may be an issue")
			# print(f"DEBUG: Note: Minikraft echoes packets back to the source IP from the received packet")
			# print(f"DEBUG: So if minikraft sees src: 10.0.2.2, the echo will go to 10.0.2.2 (wrong!)")
			# print()
			# Check TAP interface status one more time (informational only)
			# try:
			# 	result = subprocess.run(['ip', 'link', 'show', tap_interface], 
			# 	                       capture_output=True, text=True, check=False)
			# 	if 'NO-CARRIER' in result.stdout:
					# NO-CARRIER is normal for TAP interfaces - they don't have physical carrier
					# The important thing is that QEMU is running and can use the interface
					# if proc.poll() is None:
						# print(f"NOTE: TAP interface '{tap_interface}' shows NO-CARRIER (normal for TAP)")
						# print(f"      QEMU is running - networking should work despite NO-CARRIER")
					# else:
						# print(f"⚠ WARNING: QEMU process is not running!")
						# print(f"   Check QEMU errors: cat /tmp/qemu_stderr.log")
			# except:
			# 	pass
		
		# Before running test, verify QEMU is running and TAP is configured
		# if use_tap and use_minikraft:
			# print("\n" + "="*70)
			# print("DIAGNOSTIC: Checking QEMU and TAP interface status...")
			# print("="*70)
			# Check if QEMU process is running
			# try:
			# 	qemu_check = subprocess.run(['pgrep', '-f', QEMU_BIN], 
			# 	                           capture_output=True, text=True, check=False)
			# 	if qemu_check.returncode == 0:
					# print(f"✓ QEMU process is running (PID: {qemu_check.stdout.strip()})")
				# else:
					# print("✗ QEMU process not found!")
			# except:
			# 	pass
			
			# Check TAP interface
			# try:
			# 	tap_check = subprocess.run(['ip', 'link', 'show', tap_interface], 
			# 	                          capture_output=True, text=True, check=False)
			# 	if tap_check.returncode == 0:
					# print(f"✓ TAP interface '{tap_interface}' exists")
					# if 'UP' in tap_check.stdout or 'UNKNOWN' in tap_check.stdout:
						# print(f"  Interface is UP")
					# else:
						# print(f"  ⚠ Interface may not be UP")
				# else:
					# print(f"✗ TAP interface '{tap_interface}' not found!")
			# except:
			# 	pass
			
			# Check ARP entry
			# try:
			# 	arp_check = subprocess.run(['ip', 'neigh', 'show', 'dev', tap_interface], 
			# 	                          capture_output=True, text=True, check=False)
			# 	if '192.168.100.2' in arp_check.stdout:
					# print(f"✓ ARP entry exists for 192.168.100.2")
					# for line in arp_check.stdout.split('\n'):
					# 	if '192.168.100.2' in line:
							# print(f"  {line.strip()}")
				# else:
					# print(f"⚠ No ARP entry for 192.168.100.2")
					# print(f"  Try: sudo ip neigh add 192.168.100.2 lladdr 52:54:00:12:34:56 dev {tap_interface}")
			# except:
			# 	pass
			
			# print("="*70)
			# print("If packets still fail, the issue is likely:")
			# print("1. QEMU's virtio-net not forwarding packets (QEMU bug or version issue)")
			# print("2. Unikraft virtio-net driver not properly initialized")
			# print("3. Packets not reaching QEMU's TAP interface")
			# print("="*70 + "\n")
		
		try:
			# Verify test executable exists and is executable
			if test_script.endswith('.c'):
				if not os.path.isfile(test_executable):
					print(f"ERROR: Test executable not found: {test_executable}")
					print(f"       Source file: {test_script}")
					print(f"       Try compiling manually: gcc -o {test_executable} {test_script}")
					cleanup_qemu()
					sys.exit(1)
				
				# Check if executable is actually executable
				if not os.access(test_executable, os.X_OK):
					print(f"ERROR: Test executable is not executable: {test_executable}")
					print(f"       Try: chmod +x {test_executable}")
					cleanup_qemu()
					sys.exit(1)
				
				print(f"Using test executable: {test_executable}")
				
				# Quick test: try to run with --help to see if it works
				try:
					help_result = subprocess.run([test_executable, '--help'], 
					                            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
					                            text=True, timeout=2)
					if help_result.returncode == 0 or 'Usage:' in help_result.stdout or 'Usage:' in help_result.stderr:
						print(f"Test executable appears to be working (--help test passed)")
				except:
					# If --help doesn't work, that's OK - not all programs support it
					pass
			
			# Run test and capture output to both terminal and log file
			print(f"\n{'='*70}")
			print(f"Running test: {' '.join(test_cmd)}")
			print(f"{'='*70}\n")
			sys.stdout.flush()
			
			# Create log file for test output
			test_log_file = '/tmp/test_echo_server.log'
			try:
				# Clear old log file
				if os.path.exists(test_log_file):
					os.remove(test_log_file)
			except:
				pass
			
			# First, try a simple test to see if the executable works at all
			if test_script.endswith('.c'):
				print("Testing if executable works...")
				try:
					# Test with --help
					test_result_simple = subprocess.run([test_executable, '--help'], 
					                                  stdout=subprocess.PIPE, stderr=subprocess.PIPE,
					                                  text=True, timeout=2)
					if test_result_simple.stdout or test_result_simple.stderr:
						print(f"Executable --help output: stdout={len(test_result_simple.stdout)} bytes, stderr={len(test_result_simple.stderr)} bytes")
						if test_result_simple.stdout:
							print(f"Stdout: {test_result_simple.stdout[:300]}")
						if test_result_simple.stderr:
							print(f"Stderr: {test_result_simple.stderr[:300]}")
					
					# Also test with no arguments (should show usage or error)
					test_result_noargs = subprocess.run([test_executable], 
					                                   stdout=subprocess.PIPE, stderr=subprocess.PIPE,
					                                   text=True, timeout=2)
					print(f"Executable (no args) exit code: {test_result_noargs.returncode}")
					if test_result_noargs.stdout or test_result_noargs.stderr:
						print(f"  stdout={len(test_result_noargs.stdout)} bytes, stderr={len(test_result_noargs.stderr)} bytes")
						if test_result_noargs.stdout:
							print(f"  stdout: {test_result_noargs.stdout[:200]}")
						if test_result_noargs.stderr:
							print(f"  stderr: {test_result_noargs.stderr[:200]}")
				except Exception as e:
					print(f"Warning: Could not test executable: {e}")
			
			# Run test and capture output while also showing it in terminal
			# Use Popen with real-time reading to avoid pipe buffer overflow (EAGAIN errors)
			with open(test_log_file, 'w') as log_file:
				try:
					# Run the test and capture all output (unbuffered)
					print("Executing test command...")
					print(f"Full command: {' '.join(test_cmd)}")
					
					# Use Popen to read output in real-time and avoid pipe buffer overflow
					import threading
					import queue
					
					proc = subprocess.Popen(test_cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
					                       text=True, bufsize=1)  # Line buffered
					
					# Queues to collect output from threads
					stdout_queue = queue.Queue()
					stderr_queue = queue.Queue()
					
					def read_stdout():
						"""Read stdout in a separate thread"""
						try:
							for line in proc.stdout:
								stdout_queue.put(line)
						except Exception as e:
							stdout_queue.put(f"ERROR reading stdout: {e}\n")
						finally:
							stdout_queue.put(None)  # Sentinel to signal end
					
					def read_stderr():
						"""Read stderr in a separate thread"""
						try:
							for line in proc.stderr:
								stderr_queue.put(line)
						except Exception as e:
							stderr_queue.put(f"ERROR reading stderr: {e}\n")
						finally:
							stderr_queue.put(None)  # Sentinel to signal end
					
					# Start reader threads
					stdout_thread = threading.Thread(target=read_stdout, daemon=True)
					stderr_thread = threading.Thread(target=read_stderr, daemon=True)
					stdout_thread.start()
					stderr_thread.start()
					
					stdout_output = ""
					stderr_output = ""
					stdout_done = False
					stderr_done = False
					start_time = time.time()
					
					while not (stdout_done and stderr_done):
						# Read from stdout
						if not stdout_done:
							try:
								line = stdout_queue.get(timeout=0.1)
								if line is None:
									stdout_done = True
								else:
									stdout_output += line
									print(line, end='')
									sys.stdout.flush()
									log_file.write(line)
									log_file.flush()
							except queue.Empty:
								pass
						
						# Read from stderr
						if not stderr_done:
							try:
								line = stderr_queue.get(timeout=0.1)
								if line is None:
									stderr_done = True
								else:
									stderr_output += line
									print(line, end='', file=sys.stderr)
									sys.stderr.flush()
									log_file.write(f"--- STDERR ---\n{line}")
									log_file.flush()
							except queue.Empty:
								pass
						
						# Check if process finished
						if proc.poll() is not None:
							# Process finished, wait a bit for threads to finish reading remaining data
							time.sleep(0.5)
							# Try to get any remaining output
							for _ in range(10):  # Try up to 10 more times
								try:
									line = stdout_queue.get_nowait()
									if line is None:
										stdout_done = True
									else:
										stdout_output += line
										print(line, end='')
										sys.stdout.flush()
										log_file.write(line)
								except queue.Empty:
									break
							for _ in range(10):
								try:
									line = stderr_queue.get_nowait()
									if line is None:
										stderr_done = True
									else:
										stderr_output += line
										print(line, end='', file=sys.stderr)
										sys.stderr.flush()
										log_file.write(f"--- STDERR ---\n{line}")
								except queue.Empty:
									break
							break
					
					# Get final return code if not already set
					if 'test_result' not in locals() or test_result is None:
						try:
							test_result = proc.wait(timeout=5)
						except subprocess.TimeoutExpired:
							proc.kill()
							test_result = 1
					
					# Wait for threads to finish
					stdout_thread.join(timeout=2)
					stderr_thread.join(timeout=2)
					
					# If no output and non-zero exit, report error with diagnostic info
					if not stdout_output and not stderr_output and test_result != 0:
						error_msg = f"\n{'='*70}\n"
						error_msg += f"ERROR: Test exited with code {test_result} but produced no output.\n"
						error_msg += f"{'='*70}\n"
						error_msg += f"Command: {' '.join(test_cmd)}\n"
						error_msg += f"\nPossible causes:\n"
						error_msg += f"1. Test program crashed before writing any output\n"
						error_msg += f"2. Test program cannot connect to {test_host}:{test_port}\n"
						error_msg += f"3. Test executable has a runtime error\n"
						error_msg += f"\nDiagnostic steps:\n"
						error_msg += f"1. Try running manually: {' '.join(test_cmd)}\n"
						error_msg += f"2. Check if executable works: {test_executable} --help\n"
						error_msg += f"3. Check if echo server is running: cat /tmp/qemu_serial.log | grep -i 'echo server running'\n"
						error_msg += f"4. Test connectivity: ping -c 1 {test_host}\n"
						error_msg += f"5. Test UDP port: nc -u -v {test_host} {test_port} < /dev/null\n"
						error_msg += f"{'='*70}\n"
						print(error_msg, file=sys.stderr)
						log_file.write(error_msg)
						
						# Try to get more info by running with strace if available
						try:
							strace_test = subprocess.run(['which', 'strace'], 
							                            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
							                            timeout=1)
							if strace_test.returncode == 0:
								error_msg = f"\nTrying strace to diagnose the issue...\n"
								print(error_msg, file=sys.stderr)
								log_file.write(error_msg)
								# Use strace with more comprehensive tracing
								strace_result = subprocess.run(['strace', '-e', 'trace=all', '-s', '200', 
								                              '-o', '/tmp/test_strace.log'] + test_cmd,
								                             stdout=subprocess.PIPE, stderr=subprocess.PIPE,
								                             text=True, timeout=10)
								if os.path.exists('/tmp/test_strace.log'):
									try:
										with open('/tmp/test_strace.log', 'r') as f:
											strace_output = f.read()
											# Show last 100 lines for more context
											lines = strace_output.split('\n')
											last_lines = '\n'.join(lines[-100:])
											error_msg = f"\nLast 100 lines of strace output:\n{last_lines}\n"
											print(error_msg, file=sys.stderr)
											log_file.write(error_msg)
											
											# Also check for exit calls
											exit_lines = [line for line in lines if 'exit' in line.lower() or 'exit_group' in line.lower()]
											if exit_lines:
												error_msg = f"\nExit-related system calls:\n" + '\n'.join(exit_lines) + "\n"
												print(error_msg, file=sys.stderr)
												log_file.write(error_msg)
									except:
										pass
						except:
							pass
					elif test_result != 0:
						# Test failed but we have output, so just note the exit code
						error_msg = f"\nTest exited with code {test_result}\n"
						print(error_msg, file=sys.stderr)
						log_file.write(error_msg)
					
					log_file.flush()
						
				except FileNotFoundError:
					error_msg = f"ERROR: Test executable not found: {test_cmd[0]}\n"
					error_msg += f"       Full command: {' '.join(test_cmd)}\n"
					print(error_msg, file=sys.stderr)
					log_file.write(error_msg)
					log_file.flush()
					test_result = 1
				except Exception as e:
					error_msg = f"ERROR: Exception running test: {e}\n"
					error_msg += f"       Command: {' '.join(test_cmd)}\n"
					print(error_msg, file=sys.stderr)
					log_file.write(error_msg)
					log_file.flush()
					test_result = 1
			
			# Append test output to qemu_serial.log so user can see it there too
			try:
				with open(test_log_file, 'r') as log_file:
					test_output = log_file.read()
					if test_output:
						with open(qemu_stdout_log, 'a') as serial_log:
							serial_log.write(f"\n{'='*70}\n")
							serial_log.write("Test Echo Server Output:\n")
							serial_log.write(f"{'='*70}\n")
							serial_log.write(test_output)
							serial_log.write(f"{'='*70}\n")
			except:
				pass
			
			print(f"\n{'='*70}")
			print(f"Test completed with exit code: {test_result}")
			print(f"Test output saved to: {test_log_file}")
			print(f"Test output also appended to: {qemu_stdout_log}")
			print(f"{'='*70}\n")
			
			cleanup_qemu()
			sys.exit(test_result)
		except KeyboardInterrupt:
			signal_handler(None, None)
		except Exception as e:
			# print(f"Error running test script: {e}")
			cleanup_qemu()
			sys.exit(1)
	else:
		# No test script - run QEMU normally
		# print("=" * 50)
		# print("Starting QEMU")
		# print("=" * 50)
		# print("Command:", ' '.join(cmd))
		# if '--nographic' not in cmd and '-nographic' not in ' '.join(cmd):
			# print("\nNote: Close the QEMU window or press Ctrl+C here to exit")
		# print("=" * 50)
		# print()
		t = time.time()
		
		# Use Popen instead of check_call so we can handle interrupts properly
		proc = subprocess.Popen(cmd)
		
		def signal_handler(sig, frame):
			"""Handle Ctrl+C by terminating QEMU"""
			# print("\n\nInterrupted! Terminating QEMU...")
			proc.terminate()
			try:
				proc.wait(timeout=5)
			except subprocess.TimeoutExpired:
				# print("QEMU didn't terminate gracefully, killing...")
				proc.kill()
			sys.exit(0)
		
		signal.signal(signal.SIGINT, signal_handler)
		signal.signal(signal.SIGTERM, signal_handler)
		
		# Wait for process to exit
		try:
			proc.wait()
		except KeyboardInterrupt:
			signal_handler(None, None)
		
		t = time.time() - t
		# print('\nQEMU exited. Runtime:', t)

# https://github.com/unikernelLinux/ukl.git