#!/usr/bin/env python3
"""
Simple UDP Echo Client

A Python client for testing UDP echo servers.
Can be used to test echo servers running in QEMU or locally.

Usage:
    python3 echo_client.py [host] [port] [message]

Examples:
    python3 echo_client.py 127.0.0.1 8000 "Hello, echo server!"
    python3 echo_client.py 127.0.0.1 8000
    python3 echo_client.py 10.0.2.15 8000
"""

import socket
import sys
import time
import argparse


def send_echo(host, port, message, timeout=2.0):
    """Send a message to echo server and receive echo"""
    try:
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.settimeout(timeout)
        
        data = message.encode('utf-8')
        print(f"Sending to {host}:{port}: {message}")
        
        sock.sendto(data, (host, port))
        
        received_data, addr = sock.recvfrom(1024)
        received_message = received_data.decode('utf-8', errors='replace')
        
        print(f"Received from {addr[0]}:{addr[1]}: {received_message}")
        
        if received_data == data:
            print("✓ Echo matches!")
            return True
        else:
            print("✗ Echo mismatch!")
            return False
            
    except socket.timeout:
        print("✗ Timeout - no response received")
        return False
    except Exception as e:
        print(f"✗ Error: {e}")
        return False
    finally:
        sock.close()


def interactive_mode(host, port, timeout=2.0):
    """Interactive mode - send multiple messages"""
    print("=" * 70)
    print("UDP Echo Client - Interactive Mode")
    print("=" * 70)
    print(f"Target: {host}:{port}")
    print("Type messages to send (or 'quit' to exit)")
    print("=" * 70)
    print()
    
    while True:
        try:
            message = input("> ").strip()
            if not message:
                continue
            if message.lower() in ('quit', 'exit', 'q'):
                break
            
            send_echo(host, port, message, timeout)
            print()
            
        except KeyboardInterrupt:
            print("\nExiting...")
            break
        except EOFError:
            break


def main():
    parser = argparse.ArgumentParser(
        description='UDP Echo Client',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  %(prog)s 127.0.0.1 8000 "Hello, world!"
  %(prog)s 127.0.0.1 8000 --interactive
  %(prog)s 10.0.2.15 8000 --packets 5
        """
    )
    
    parser.add_argument('host', nargs='?', default='127.0.0.1',
                       help='Echo server hostname or IP (default: 127.0.0.1)')
    parser.add_argument('port', nargs='?', type=int, default=8015,
                       help='Echo server port (default: 8015)')
    parser.add_argument('message', nargs='?',
                       help='Message to send (if not provided, uses interactive mode)')
    parser.add_argument('-i', '--interactive', action='store_true',
                       help='Interactive mode (send multiple messages)')
    parser.add_argument('-p', '--packets', type=int, default=1,
                       help='Number of packets to send (default: 1)')
    parser.add_argument('-d', '--delay', type=float, default=0.5,
                       help='Delay between packets in seconds (default: 0.5)')
    parser.add_argument('-t', '--timeout', type=float, default=2.0,
                       help='Timeout in seconds (default: 2.0)')
    
    args = parser.parse_args()
    
    # Interactive mode
    if args.interactive or not args.message:
        interactive_mode(args.host, args.port, args.timeout)
        return
    
    # Single or multiple packets
    success_count = 0
    for i in range(args.packets):
        if args.packets > 1:
            message = f"{args.message} (#{i+1})"
        else:
            message = args.message
        
        if send_echo(args.host, args.port, message, args.timeout):
            success_count += 1
        
        if i < args.packets - 1:
            time.sleep(args.delay)
    
    if args.packets > 1:
        print(f"\nResults: {success_count}/{args.packets} successful")
    
    sys.exit(0 if success_count == args.packets else 1)


if __name__ == "__main__":
    main()

