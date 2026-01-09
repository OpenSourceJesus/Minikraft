/*
 * Simple UDP Echo Server in C
 *
 * A minimal UDP echo server that listens for packets and echoes them back.
 * Similar functionality to echo_server.py.
 *
 * Usage:
 *     ./echo_server [host] [port]
 *
 * Examples:
 *     ./echo_server 127.0.0.1 7
 *     ./echo_server 0.0.0.0 7
 *     ./echo_server localhost 8080
 */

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

/* Global variables for signal handling */
static volatile bool running = true;
static int sockfd = -1;

/* Statistics */
static struct {
    unsigned long packets_received;
    unsigned long packets_sent;
    unsigned long errors;
} stats = {0, 0, 0};

/* Signal handler for graceful shutdown */
void signal_handler(int sig) {
    (void)sig; /* Suppress unused parameter warning */
    printf("\n\nShutting down echo server...\n");
    running = false;
    if (sockfd >= 0) {
        close(sockfd);
        sockfd = -1;
    }
}

/* Print server statistics */
void print_stats(void) {
    printf("\n");
    printf("============================================================\n");
    printf("Echo Server Statistics\n");
    printf("============================================================\n");
    printf("Packets received: %lu\n", stats.packets_received);
    printf("Packets echoed:   %lu\n", stats.packets_sent);
    printf("Errors:           %lu\n", stats.errors);
    printf("============================================================\n");
}

/* Resolve hostname to IP address */
int resolve_host(const char *hostname, struct sockaddr_in *addr) {
    struct hostent *he;
    struct in_addr ipv4_addr;
    
    /* Try to parse as IP address first */
    if (inet_aton(hostname, &ipv4_addr) != 0) {
        addr->sin_addr = ipv4_addr;
        return 0;
    }
    
    /* Try to resolve as hostname */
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

/* Main server loop */
int run_server(const char *host, int port) {
    struct sockaddr_in server_addr, client_addr;
    socklen_t client_len = sizeof(client_addr);
    char buffer[BUFFER_SIZE];
    ssize_t bytes_received, bytes_sent;
    char client_ip[INET_ADDRSTRLEN];
    char server_ip[INET_ADDRSTRLEN];
    int opt = 1;
    
    /* Create UDP socket */
    sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    if (sockfd < 0) {
        fprintf(stderr, "ERROR: Failed to create socket: %s\n", strerror(errno));
        return 1;
    }
    
    /* Set socket option to reuse address */
    if (setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        fprintf(stderr, "WARNING: Failed to set SO_REUSEADDR: %s\n", strerror(errno));
    }
    
    /* Initialize server address structure */
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    
    /* Resolve host */
    if (resolve_host(host, &server_addr) < 0) {
        fprintf(stderr, "ERROR: Failed to resolve host '%s': %s\n", host, strerror(errno));
        close(sockfd);
        return 1;
    }
    
    /* Bind socket */
    if (bind(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        if (errno == EACCES) {
            fprintf(stderr, "ERROR: Permission denied binding to port %d\n", port);
            fprintf(stderr, "Port %d may require root privileges.\n", port);
            fprintf(stderr, "Try using a port >= 1024 (e.g., 8080) or run with sudo:\n");
            fprintf(stderr, "  sudo ./echo_server %s %d\n", host, port);
        } else {
            fprintf(stderr, "ERROR: Failed to bind to %s:%d: %s\n", host, port, strerror(errno));
            if (port < 1024) {
                fprintf(stderr, "Note: Ports < 1024 typically require root privileges on Linux\n");
            }
        }
        close(sockfd);
        return 1;
    }
    
    /* Get the actual address we're bound to */
    socklen_t server_len = sizeof(server_addr);
    if (getsockname(sockfd, (struct sockaddr *)&server_addr, &server_len) < 0) {
        fprintf(stderr, "WARNING: Failed to get socket name: %s\n", strerror(errno));
        inet_ntop(AF_INET, &server_addr.sin_addr, server_ip, INET_ADDRSTRLEN);
    } else {
        inet_ntop(AF_INET, &server_addr.sin_addr, server_ip, INET_ADDRSTRLEN);
    }
    
    printf("============================================================\n");
    printf("UDP Echo Server\n");
    printf("============================================================\n");
    printf("Listening on: %s:%d\n", server_ip, ntohs(server_addr.sin_port));
    printf("Press Ctrl+C to stop\n");
    printf("============================================================\n");
    printf("\n");
    
    /* Main loop */
    while (running) {
        /* Receive packet */
        bytes_received = recvfrom(sockfd, buffer, BUFFER_SIZE - 1, 0,
                                  (struct sockaddr *)&client_addr, &client_len);
        
        if (bytes_received < 0) {
            if (running) {
                stats.errors++;
                fprintf(stderr, "ERROR: Socket error: %s\n", strerror(errno));
            }
            continue;
        }
        
        stats.packets_received++;
        buffer[bytes_received] = '\0'; /* Null-terminate for display */
        
        /* Get client IP address */
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
        
        /* Echo it back */
        bytes_sent = sendto(sockfd, buffer, bytes_received, 0,
                           (struct sockaddr *)&client_addr, client_len);
        
        if (bytes_sent < 0) {
            stats.errors++;
            fprintf(stderr, "ERROR: Failed to send echo to %s:%d: %s\n",
                    client_ip, ntohs(client_addr.sin_port), strerror(errno));
        } else {
            stats.packets_sent++;
            
            /* Try to display as text (for printable characters) */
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
                /* Truncate for display if too long */
                char display[51];
                size_t display_len = (bytes_received < 50) ? bytes_received : 50;
                memcpy(display, buffer, display_len);
                display[display_len] = '\0';
                printf("[%lu] Echoed %zd bytes from %s:%d: %s\n",
                       stats.packets_received, bytes_received,
                       client_ip, ntohs(client_addr.sin_port), display);
            } else {
                printf("[%lu] Echoed %zd bytes from %s:%d\n",
                       stats.packets_received, bytes_received,
                       client_ip, ntohs(client_addr.sin_port));
            }
        }
    }
    
    return 0;
}

int main(int argc, char *argv[]) {
    const char *host = "127.0.0.1";
    int port = 8000;
    
    /* Parse command line arguments */
    if (argc >= 2) {
        host = argv[1];
    }
    if (argc >= 3) {
        port = atoi(argv[2]);
        if (port < 1 || port > 65535) {
            fprintf(stderr, "ERROR: Port must be between 1 and 65535\n");
            return 1;
        }
    }
    
    /* Set up signal handler */
    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);
    
    /* Run server */
    int result = run_server(host, port);
    
    /* Print statistics */
    print_stats();
    
    return result;
}

