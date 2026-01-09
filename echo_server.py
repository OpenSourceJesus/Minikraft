#!/usr/bin/env python3
"""
Simple UDP Echo Server

A minimal UDP echo server that listens for packets and echoes them back.
Useful for testing the echo server test script.

Usage:
    python3 echo_server.py [host] [port]

Examples:
    python3 echo_server.py 127.0.0.1 7
    python3 echo_server.py 0.0.0.0 7
    python3 echo_server.py localhost 8080
"""

import socket
import sys
import signal
import argparse

class EchoServer:
    """Simple UDP echo server"""
    
    def __init__(self, host: str, port: int):
        self.host = host
        self.port = port
        self.sock = None
        self.running = True
        self.stats = {
            'packets_received': 0,
            'packets_sent': 0,
            'errors': 0
        }
    
    def signal_handler(self, sig, frame):
        """Handle Ctrl+C gracefully"""
        print("\n\nShutting down echo server...")
        self.running = False
        if self.sock:
            self.sock.close()
        self.print_stats()
        sys.exit(0)
    
    def print_stats(self):
        """Print server statistics"""
        print("\n" + "=" * 60)
        print("Echo Server Statistics")
        print("=" * 60)
        print(f"Packets received: {self.stats['packets_received']}")
        print(f"Packets echoed:   {self.stats['packets_sent']}")
        print(f"Errors:           {self.stats['errors']}")
        print("=" * 60)
    
    def run(self):
        """Run the echo server"""
        # Set up signal handler
        signal.signal(signal.SIGINT, self.signal_handler)
        
        # Create UDP socket
        try:
            self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            self.sock.bind((self.host, self.port))
        except PermissionError:
            print(f"ERROR: Permission denied binding to port {self.port}")
            print(f"Port {self.port} may require root privileges.")
            print(f"Try using a port >= 1024 (e.g., 8080) or run with sudo:")
            print(f"  sudo python3 echo_server.py {self.host} {self.port}")
            sys.exit(1)
        except OSError as e:
            print(f"ERROR: Failed to bind to {self.host}:{self.port}: {e}")
            if self.port < 1024:
                print(f"Note: Ports < 1024 typically require root privileges on Linux")
            sys.exit(1)
        except Exception as e:
            print(f"ERROR: Failed to create socket: {e}")
            sys.exit(1)
        
        # Get the actual address we're bound to
        actual_host, actual_port = self.sock.getsockname()
        
        print("=" * 60)
        print("UDP Echo Server")
        print("=" * 60)
        print(f"Listening on: {actual_host}:{actual_port}")
        print(f"Press Ctrl+C to stop")
        print("=" * 60)
        print()
        
        # Main loop
        while self.running:
            try:
                # Receive packet
                data, addr = self.sock.recvfrom(4096)
                self.stats['packets_received'] += 1
                
                # Echo it back
                try:
                    self.sock.sendto(data, addr)
                    self.stats['packets_sent'] += 1
                    
                    # Try to decode as text for display
                    try:
                        message = data.decode('utf-8', errors='ignore')
                        print(f"[{self.stats['packets_received']}] Echoed {len(data)} bytes from {addr[0]}:{addr[1]}: {message[:50]}")
                    except:
                        print(f"[{self.stats['packets_received']}] Echoed {len(data)} bytes from {addr[0]}:{addr[1]}")
                        
                except Exception as e:
                    self.stats['errors'] += 1
                    print(f"ERROR: Failed to send echo to {addr}: {e}")
                    
            except socket.error as e:
                if self.running:
                    self.stats['errors'] += 1
                    print(f"ERROR: Socket error: {e}")
            except Exception as e:
                if self.running:
                    self.stats['errors'] += 1
                    print(f"ERROR: Unexpected error: {e}")


def main():
    """Main entry point"""
    parser = argparse.ArgumentParser(
        description='Simple UDP echo server',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  %(prog)s 127.0.0.1 8000
  %(prog)s 0.0.0.0 8000
  %(prog)s localhost 8080
        """
    )
    
    parser.add_argument('host', nargs='?', default='127.0.0.1',
                       help='Host to bind to (default: 127.0.0.1)')
    parser.add_argument('port', nargs='?', type=int, default=8000,
                       help='Port to listen on (default: 8000)')
    
    args = parser.parse_args()
    
    # Check if port is valid
    if args.port < 1 or args.port > 65535:
        print(f"ERROR: Port must be between 1 and 65535")
        sys.exit(1)
    
    # Create and run server
    server = EchoServer(args.host, args.port)
    try:
        server.run()
    except KeyboardInterrupt:
        server.signal_handler(None, None)
    except Exception as e:
        print(f"\nERROR: {e}")
        sys.exit(1)


if __name__ == "__main__":
    main()

