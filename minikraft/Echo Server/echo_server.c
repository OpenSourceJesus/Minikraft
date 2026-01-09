#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#define BUFFER_SIZE 1024

/**
 * ECHO CLIENT - Run this on your Host OS
 * Connects to the host port that QEMU is forwarding.
 */
int main(int argc, char const *argv[]) {
    if (argc < 3) {
        printf("Usage: %s <IP> <PORT>\n", argv[0]);
        printf("Example: %s 127.0.0.1 12345\n", argv[0]);
        return -1;
    }

    int sock = 0;
    struct sockaddr_in serv_addr;
    char buffer[BUFFER_SIZE] = {0};
    char input[BUFFER_SIZE] = {0};

    if ((sock = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        printf("\n Socket creation error \n");
        return -1;
    }

    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(atoi(argv[2]));

    // Convert IPv4 address from text to binary form
    if (inet_pton(AF_INET, argv[1], &serv_addr.sin_addr) <= 0) {
        printf("\nInvalid address/ Address not supported \n");
        return -1;
    }

    if (connect(sock, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        printf("\nConnection Failed. Is QEMU running with hostfwd?\n");
        return -1;
    }

    printf("Connected to QEMU guest. Type messages below (Ctrl+C to quit):\n");

    while (1) {
        printf("> ");
        if (fgets(input, BUFFER_SIZE, stdin) == NULL) break;

        send(sock, input, strlen(input), 0);
        
        int valread = read(sock, buffer, BUFFER_SIZE);
        if (valread > 0) {
            printf("Echo from Guest: %s", buffer);
        }
        memset(buffer, 0, BUFFER_SIZE);
    }

    close(sock);
    return 0;
}