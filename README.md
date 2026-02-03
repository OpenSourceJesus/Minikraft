# pythonlinux

Build and run Linux kernels, MiniKraft unikernels, and Unikraft applications with QEMU. Single Python script for kernel builds, VM launch, and optional benchmarking.

## Overview

- **mklinux.py** – Main entry point: builds/runs Linux, runs the MiniKraft unikernel, or sets up/builds/runs Unikraft apps in QEMU.
- **minikraft/** – Minimal unikernel with networking, threading, and a Python-based build; see [minikraft/README.md](minikraft/README.md).
- **benchmark_packets.py** – Compares packet latency and throughput between MiniKraft and a Linux guest.

## Requirements

- **Python 3**
- **QEMU** – `qemu-system-x86_64` (required; system install or use the script’s bundled build)
- **GCC toolchain** – For building Linux/minikraft and compiling C test programs
- **Linux kernel build (optional)** – For `--run` (Linux): `libncurses-dev`, `flex`, `bison`, `libelf-dev`, etc.

**Python dependencies** (optional; only needed for `benchmark_packets.py` to generate plots):

```bash
pip install -r requirements.txt
```

Core scripts (`mklinux.py`, `minikraft/build.py`) use only the standard library.

**System packages** (Ubuntu/Debian):

```bash
sudo apt-get install python3 qemu-system-x86 gcc
# For Linux kernel build:
# sudo apt-get install libncurses-dev gawk flex bison openssl libssl-dev libelf-dev libudev-dev libpci-dev libiberty-dev autoconf bc cpio xz-utils
```

For **Unikraft** workflows you need [kraft](https://github.com/unikraft/kraftkit):  
`curl --proto '=https' --tlsv1.2 -sSf https://get.kraftkit.sh | sh`

## Quick start

**Note:** The first time you run `mklinux.py` it can take a while: the script may clone and (for some modes) build CPython and the Linux kernel if they are not already present.

**Run MiniKraft (unikernel) in QEMU:**

```bash
python3 mklinux.py --minikraft
```

**Run Linux kernel in QEMU:**

```bash
python3 mklinux.py --run
# With KVM (faster):
python3 mklinux.py --run --kvm
```

**Run Unikraft app (e.g. helloworld):**

```bash
python3 mklinux.py --unikraft --app helloworld
python3 mklinux.py --unikraft --app-path ./my-unikraft-app --memory 1G --nographic
```

## mklinux.py usage

### Linux kernel

| Command | Description |
|--------|-------------|
| `python3 mklinux.py --run` | Build (if needed) and run Linux kernel in QEMU |
| `python3 mklinux.py --run --kvm` | Same, with KVM acceleration |
| `python3 mklinux.py --install` | Install apt packages for kernel build |

Uses a local `linux/` tree (cloned automatically if missing). By default uses a script-bundled QEMU; use `--system-qemu` to use the system `qemu-system-x86_64`.

### MiniKraft unikernel

| Command | Description |
|--------|-------------|
| `python3 mklinux.py --minikraft` | Build minikraft and run in QEMU (GUI) |
| `python3 mklinux.py --minikraft --nographic` | Run in terminal (no window) |
| `python3 mklinux.py --run --minikraft @benchmark_packets.py` | Run MiniKraft, then run packet benchmark against it |

Minikraft is built via `minikraft/build.py`; the script invokes it and then starts QEMU. Exiting QEMU: `Ctrl+A` then `X`.

### Unikraft

| Command | Description |
|--------|-------------|
| `python3 mklinux.py --setup-unikraft [--app NAME] [--app-path PATH]` | Create/set up Unikraft app (requires kraft) |
| `python3 mklinux.py --build-unikraft [--app NAME] [--app-path PATH]` | Build Unikraft app |
| `python3 mklinux.py --unikraft [--app NAME] [--app-path PATH]` | Build (if needed) and run in QEMU |

Options for `--unikraft`:

- `--memory SIZE` – Guest RAM (e.g. `1G`)
- `--nographic` – No graphical window (serial only)
- `--no-network` – Disable network
- `--no-kvm` – Disable KVM

### Test scripts with `--run`

After `--run` you can pass a test script with `@path`; the script starts the VM (Linux or MiniKraft), then runs the test (e.g. benchmark), then exits.

```bash
python3 mklinux.py --run --minikraft @benchmark_packets.py
python3 mklinux.py --run --minikraft @/path/to/test.py --packets 100
```

Supported: `.py` (run with `python3`), `.c` (compiled with gcc then run), or any executable.

### Other flags

- **`--system-qemu`** – Use system `qemu-system-x86_64` instead of the bundled QEMU (also used by `benchmark_packets.py`).
- **`--build-cpython`** / **`--static`** – CPython build options (see script docstring); not required for normal kernel/unikernel runs.

## Benchmarking

Compare MiniKraft vs Linux packet performance (run from repo root, often with sudo for raw/TAP access):

```bash
sudo python3 benchmark_packets.py
# Options: --packets N, --runs N, --system-qemu, --host, --port, --output FILE
```

See `benchmark_packets.py` docstring and [minikraft/README.md](minikraft/README.md) for TAP/setup and result interpretation.

## Project layout

```
pythonlinux/
├── README.md           # This file
├── requirements.txt   # Python deps (optional; for benchmark plots)
├── mklinux.py         # Build & run Linux / MiniKraft / Unikraft in QEMU
├── benchmark_packets.py # Packet benchmark: MiniKraft vs Linux
├── minikraft/         # Minimal unikernel (see minikraft/README.md)
│   ├── build.py
│   ├── src/
│   └── ...
└── .gitignore
```

Linux kernel, QEMU, and Unikraft app trees are created or used outside this repo by `mklinux.py` (e.g. `linux/`, `qemu-10.2.0/`).

## License

See [minikraft/LICENSE](minikraft/LICENSE) for the MiniKraft component. The rest of the project may be under the same or a separate license; check repository and file headers.
