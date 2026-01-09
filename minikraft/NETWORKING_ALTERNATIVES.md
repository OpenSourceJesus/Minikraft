# QEMU Networking Alternatives to User-Mode

## Problem with User-Mode Networking
QEMU's user-mode networking (SLIRP) has limitations:
- UDP forwarding is unreliable
- Doesn't work well with raw Ethernet packets
- Limited control over network configuration

## Alternative 1: TAP Networking (Recommended)

### Advantages
- ✅ Works reliably with raw Ethernet packets
- ✅ Full control over network configuration
- ✅ Better performance
- ✅ Works with both UDP and TCP
- ✅ Guest appears as separate host on network

### Disadvantages
- ❌ Requires root privileges
- ❌ Requires host network configuration
- ❌ More setup steps

### Setup Steps

#### 1. Create TAP Interface
```bash
# Create TAP interface
sudo ip tuntap add mode tap name tap0

# Configure IP address
sudo ip addr add 192.168.100.1/24 dev tap0

# Bring interface up
sudo ip link set tap0 up

# Enable IP forwarding (if needed)
sudo sysctl -w net.ipv4.ip_forward=1
```

#### 2. Update QEMU Command
In `build.py`, change the network configuration:
```python
"-netdev", "tap,id=mynet0,ifname=tap0,script=no,downscript=no",
"-device", "virtio-net-pci,netdev=mynet0"
```

#### 3. Configure Guest IP (in MiniKraft)
The guest should use IP: `192.168.100.2`
- Gateway: `192.168.100.1` (host)
- Netmask: `255.255.255.0` or `/24`

#### 4. Test from Host
```bash
# Send UDP packet to guest
python3 test_udp_echo.py 192.168.100.2 8000
```

#### 5. Cleanup (when done)
```bash
sudo ip link set tap0 down
sudo ip tuntap del mode tap name tap0
```

### Automated TAP Setup Script
See `setup_tap.sh` below for automated setup.

## Alternative 2: Bridge Networking

Similar to TAP but connects to a bridge interface.

### Setup
```bash
# Create bridge
sudo ip link add name br0 type bridge
sudo ip link set br0 up

# Add physical interface to bridge (optional)
# sudo ip link set eth0 master br0

# Create TAP and add to bridge
sudo ip tuntap add mode tap name tap0
sudo ip link set tap0 master br0
sudo ip link set tap0 up

# Configure bridge IP
sudo ip addr add 192.168.100.1/24 dev br0
```

### QEMU Command
```python
"-netdev", "tap,id=mynet0,ifname=tap0,script=no,downscript=no",
"-device", "virtio-net-pci,netdev=mynet0"
```

## Alternative 3: Socket Networking

For point-to-point connections between QEMU instances.

### QEMU Command
```python
# Server side
"-netdev", "socket,id=mynet0,listen=:1234",
"-device", "virtio-net-pci,netdev=mynet0"

# Client side
"-netdev", "socket,id=mynet0,connect=127.0.0.1:1234",
"-device", "virtio-net-pci,netdev=mynet0"
```

**Use case**: Connect two QEMU guests directly.

## Alternative 4: VDE (Virtual Distributed Ethernet)

Less common, requires VDE installation.

### Setup
```bash
# Install VDE
sudo apt-get install vde2

# Create switch
vde_switch -s /tmp/vde.ctl -M /tmp/vde.mgmt

# Create TAP
sudo vde_tunctl -t tap0
sudo ip addr add 192.168.100.1/24 dev tap0
sudo ip link set tap0 up

# Connect TAP to VDE
sudo vde_plug2tap -s /tmp/vde.ctl tap0
```

### QEMU Command
```python
"-netdev", "vde,id=mynet0,sock=/tmp/vde.ctl",
"-device", "virtio-net-pci,netdev=mynet0"
```

## Comparison Table

| Method | Root Required | Setup Complexity | Reliability | Performance |
|--------|--------------|------------------|-------------|-------------|
| User-mode | No | Easy | Poor (UDP) | Medium |
| TAP | Yes | Medium | Excellent | Excellent |
| Bridge | Yes | High | Excellent | Excellent |
| Socket | No | Easy | Good | Good |
| VDE | Yes | High | Good | Good |

## Recommendation

**Use TAP networking** for MiniKraft:
- Most reliable with raw Ethernet
- Standard approach for kernel development
- Better debugging capabilities
- Works with both UDP and TCP

## Implementation

I can update `build.py` to support TAP networking with an option to switch between user-mode and TAP.

