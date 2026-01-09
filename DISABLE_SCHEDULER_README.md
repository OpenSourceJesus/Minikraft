# Disable Scheduler Kernel Module

This kernel module uses the Linux CPU hotplug infrastructure to take a CPU offline, which prevents the scheduler from assigning tasks to that CPU core. It uses the `remove_cpu()` and `add_cpu()` kernel API functions.

## ⚠️ WARNING ⚠️

**USE WITH CAUTION!**

- Takes the specified CPU core **offline** using CPU hotplug
- All tasks on that CPU will be **migrated** to other CPUs
- The scheduler will **not** assign new tasks to the offline CPU
- System performance will degrade as one CPU is unavailable
- **Cannot take CPU 0 (boot CPU) offline** - use CPU 1 or higher
- The CPU will be completely unavailable until the module is unloaded
- On single-core systems or systems with only 2 CPUs, this will significantly impact performance

**This is safer than freezing the CPU** because:
- Tasks are properly migrated away (no hanging processes)
- The scheduler knows the CPU is offline and won't assign tasks to it
- New programs won't hang because the scheduler avoids offline CPUs

## Building

```bash
make -f Makefile.disable_scheduler
```

This will create `disable_scheduler.ko`.

## Loading

```bash
# Load on CPU 1 (default - CPU 0 cannot be taken offline)
sudo insmod disable_scheduler.ko

# Load on a specific CPU (e.g., CPU 2)
sudo insmod disable_scheduler.ko cpu=2

# Note: CPU 0 cannot be taken offline (boot CPU requirement)
```

## Unloading

```bash
sudo rmmod disable_scheduler
```

**IMPORTANT:** If the system becomes unresponsive, you may need to reboot or use a watchdog to unload the module.

## Module Parameters

- `cpu` (int): CPU core number to take offline (default: 1, cannot use CPU 0)

## How It Works

1. Uses `remove_cpu()` to take the CPU offline via CPU hotplug infrastructure
2. The kernel scheduler migrates all tasks away from the CPU
3. The scheduler marks the CPU as offline in its CPU mask
4. The scheduler will not assign new tasks to offline CPUs
5. On module unload, uses `add_cpu()` to bring the CPU back online
6. Tasks can then be scheduled on the CPU again

## Checking Status

```bash
# View kernel messages
dmesg | grep disable_scheduler

# Check if module is loaded
lsmod | grep disable_scheduler

# View module info
modinfo disable_scheduler.ko
```

## Testing

On a multi-core system, you can verify the CPU is offline:

```bash
# Before loading - check online CPUs
cat /proc/cpuinfo | grep processor

# Load module
sudo insmod disable_scheduler.ko cpu=1

# Check CPU status - CPU 1 should show as offline
cat /sys/devices/system/cpu/cpu1/online
# Should output: 0

# Check dmesg for module messages
dmesg | tail -20

# Unload module
sudo rmmod disable_scheduler

# CPU 1 should be back online
cat /sys/devices/system/cpu/cpu1/online
# Should output: 1
```

## Benefits Over Freezing Approach

This module is **safer and better** than freezing a CPU because:

1. **No hanging processes** - Tasks are properly migrated away
2. **Scheduler awareness** - The scheduler knows the CPU is offline and avoids it
3. **New programs work** - Applications won't hang because the scheduler won't assign threads to offline CPUs
4. **Clean shutdown** - Uses proper CPU hotplug infrastructure
5. **No watchdog issues** - CPU is properly offline, not stuck in a loop

## Using with System Load

When a CPU is taken offline:
- System load will be distributed across remaining CPUs
- Performance will be reduced but the system will remain responsive
- All programs should continue to work normally (just slower)

## Cleanup

```bash
# Remove build artifacts
make -f Makefile.disable_scheduler clean
```

