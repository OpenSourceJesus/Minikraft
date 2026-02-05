# TCP vs UDP for Echo Server

## Current Situation
UDP packets are not being received by MiniKraft via QEMU user-mode networking with hostfwd.

## TCP vs UDP with QEMU User-Mode Networking

### UDP Issues
- QEMU user-mode networking (SLIRP) has **known issues with UDP forwarding**
- UDP packets may not be reliably forwarded to the guest
- This is a limitation of the SLIRP backend

### TCP Advantages
- TCP forwarding is **more reliable** in QEMU user-mode networking
- TCP connections are better handled by SLIRP
- More likely to work with hostfwd

### TCP Disadvantages
- **Much more complex** to implement:
  - Requires 3-way handshake (SYN, SYN-ACK, ACK)
  - Requires sequence numbers and acknowledgments
  - Requires connection state management
  - Requires window management
  - Requires retransmission logic
  - Requires connection teardown (FIN)
- Would need to implement a significant portion of TCP protocol
- Much more code than UDP echo

## Recommendation

### Option 1: Verify Network Device First
Before implementing TCP, verify the network device is working:
- Check if you see `[RX] *** PACKET RECEIVED ***` messages
- Check if ARP packets are received (would confirm device works)
- If NO packets are received at all, TCP won't help either

### Option 2: Use TAP Networking (Recommended)
TAP networking works reliably with raw Ethernet packets:
- Requires root privileges
- More reliable than user-mode networking
- Works with both UDP and TCP
- Better performance

### Option 3: Implement TCP (If Needed)
If you must use user-mode networking and UDP doesn't work:
- TCP would be more reliable
- But requires implementing TCP protocol (complex)
- Would need ~500+ lines of code for basic TCP echo

## Quick Test: Are Packets Reaching the Device?

Check MiniKraft console for:
1. `[RX] *** PACKET RECEIVED ***` - If you see this, packets ARE arriving
2. `[DEBUG] ARP packet received` - If you see this, device works but hostfwd might not
3. No packet messages at all - Device might not be receiving anything

If you're NOT seeing ANY `[RX] *** PACKET RECEIVED ***` messages, then:
- The problem is at the network device level
- TCP won't help (packets aren't reaching the device)
- Need to fix the network device setup or use TAP

## Next Steps

1. **First**: Check if you see ANY `[RX] *** PACKET RECEIVED ***` messages
   - If YES: Problem is with UDP packet processing (TCP might help)
   - If NO: Problem is with network device (TCP won't help)

2. **If no packets received**: Try TAP networking instead

3. **If packets received but not echoed**: Check why UDP packets are being filtered out

4. **If you want TCP**: I can help implement a basic TCP echo server, but it's complex

