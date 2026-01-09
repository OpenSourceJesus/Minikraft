/*
 * Minimal init program for QEMU echo server test
 * This program execs the echo server with the correct arguments
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

int main(int argc, char *argv[]) {
    printf("============================================================\n");
    printf("QEMU Echo Server Test Environment\n");
    printf("============================================================\n");
    printf("Starting echo server...\n");
    printf("\n");
    
    // Exec the echo server
    // argv[0] should be the path to echo_server
    // We'll use /echo_server as the path
    char *echo_server_path = "/echo_server";
    char *echo_server_args[] = {
        "echo_server",
        "0.0.0.0",  // Bind to all interfaces
        "8000",     // Port (will be overridden by environment if needed)
        NULL
    };
    
    // Check if port is provided via environment
    const char *port_env = getenv("ECHO_PORT");
    if (port_env) {
        echo_server_args[2] = (char *)port_env;
    }
    
    execv(echo_server_path, echo_server_args);
    
    // If execv fails, print error and exit
    perror("Failed to exec echo server");
    return 1;
}

