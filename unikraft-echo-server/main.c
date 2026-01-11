#include <uk/config.h>
#include <uk/print.h>
#include <uk/plat/bootstrap.h>
#include <uk/plat/time.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <errno.h>
#include <string.h>

#define ECHO_PORT 8015
#define BUFFER_SIZE 1024

static int udp_echo_server(void)
{
	int sockfd;
	struct sockaddr_in server_addr, client_addr;
	char buffer[BUFFER_SIZE];
	socklen_t addr_len = sizeof(client_addr);
	ssize_t received;
	int ret;

	uk_pr_info("Unikraft UDP Echo Server\n");
	uk_pr_info("Starting on port %d...\n", ECHO_PORT);

	// Create UDP socket
	sockfd = lwip_socket(AF_INET, SOCK_DGRAM, 0);
	if (sockfd < 0) {
		uk_pr_err("Failed to create socket: %d\n", errno);
		return -1;
	}

	// Set socket options - allow address reuse
	int opt = 1;
	if (lwip_setsockopt(sockfd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
		uk_pr_warn("Failed to set SO_REUSEADDR\n");
	}

	// Bind socket
	memset(&server_addr, 0, sizeof(server_addr));
	server_addr.sin_family = AF_INET;
	server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
	server_addr.sin_port = htons(ECHO_PORT);

	ret = lwip_bind(sockfd, (struct sockaddr *)&server_addr, sizeof(server_addr));
	if (ret < 0) {
		uk_pr_err("Failed to bind socket to port %d: %d\n", ECHO_PORT, errno);
		lwip_close(sockfd);
		return -1;
	}

	uk_pr_info("UDP echo server is listening on port %d\n", ECHO_PORT);
	uk_pr_info("Ready to echo packets...\n");

	// Echo loop
	while (1) {
		// Receive packet
		received = lwip_recvfrom(sockfd, buffer, BUFFER_SIZE - 1, 0,
					  (struct sockaddr *)&client_addr, &addr_len);
		if (received < 0) {
			uk_pr_err("Error receiving data: %d\n", errno);
			continue;
		}

		if (received == 0) {
			continue;
		}

		// Null-terminate for printing (safety)
		buffer[received] = '\0';

		// Print received data
		char client_ip[16];
		inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, sizeof(client_ip));
		uk_pr_info("Received %zd bytes from %s:%d\n", received, client_ip, ntohs(client_addr.sin_port));

		// Echo back the data
		ssize_t sent = lwip_sendto(sockfd, buffer, received, 0,
					   (struct sockaddr *)&client_addr, addr_len);
		if (sent < 0) {
			uk_pr_err("Error sending echo: %d\n", errno);
		} else if (sent != received) {
			uk_pr_warn("Sent %zd bytes, expected %zd\n", sent, received);
		} else {
			uk_pr_info("Echoed %zd bytes back to %s:%d\n", sent, client_ip, ntohs(client_addr.sin_port));
		}
	}

	// Should never reach here, but close socket if we do
	lwip_close(sockfd);
	return 0;
}

// Strong main() function - will override weak main() from libukboot
// when linked after libukboot_main
int main(int argc, char *argv[])
{
	uk_pr_info("Unikraft UDP Echo Server Application\n");
	uk_pr_info("=====================================\n");

	// Start the echo server
	return udp_echo_server();
}
