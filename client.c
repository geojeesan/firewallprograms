#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <unistd.h>

#define BUFFERLENGTH 1024

int main(int argc, char *argv[]) {
    int sockfd, res;
    struct addrinfo hints, *result, *rp;
    char buffer[BUFFERLENGTH];

    if (argc < 4) {
        fprintf(stderr, "usage %s hostname port command [args]\n", argv[0]);
        exit(1);
    }

    memset(&hints, 0, sizeof(struct addrinfo));
    hints.ai_family = AF_UNSPEC;    /* Allow IPv4 or IPv6 */
    hints.ai_socktype = SOCK_STREAM; /* Datagram socket */
    hints.ai_flags = 0;
    hints.ai_protocol = 0;          /* Any protocol */

    res = getaddrinfo(argv[1], argv[2], &hints, &result);
    if (res != 0) {
        fprintf(stderr, "getaddrinfo: %s\n", gai_strerror(res));
        exit(1);
    }

    /* Iterate through the address list and try to connect */
    for (rp = result; rp != NULL; rp = rp->ai_next) {
        sockfd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sockfd == -1)
            continue;

        if (connect(sockfd, rp->ai_addr, rp->ai_addrlen) != -1)
            break;                  /* Success */

        close(sockfd);
    }

    if (rp == NULL) {               /* No address succeeded */
        fprintf(stderr, "Could not connect\n");
        exit(1);
    }

    freeaddrinfo(result);           /* No longer needed */

    /* Send command to server */
    memset(buffer, 0, BUFFERLENGTH);
    snprintf(buffer, BUFFERLENGTH, "%s", argv[3]);
    if (argc > 4) {
        for (int i = 4; i < argc; i++) {
            strncat(buffer, " ", BUFFERLENGTH - strlen(buffer) - 1);
            strncat(buffer, argv[i], BUFFERLENGTH - strlen(buffer) - 1);
        }
    }
    if (send(sockfd, buffer, strlen(buffer), 0) == -1) {
        fprintf(stderr, "Error sending command\n");
        exit(1);
    }

    /* Receive response from server */
    memset(buffer, 0, BUFFERLENGTH);
    if (recv(sockfd, buffer, BUFFERLENGTH - 1, 0) == -1) {
        fprintf(stderr, "Error receiving response\n");
        exit(1);
    }

    printf("%s\n", buffer);

    close(sockfd);

    return 0;
}
