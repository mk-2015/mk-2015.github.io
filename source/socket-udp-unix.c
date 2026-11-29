/*
 * socket-udp-unix.c
 *
 * Minimal UDP datagram client using POSIX / UNIX / Linux sockets.
 * Resolves a host/port with getaddrinfo(), creates a SOCK_DGRAM socket,
 * sends a datagram with sendto(), applies a receive timeout, and waits for
 * a reply with recvfrom().
 *
 * Build example (Linux / BSD / MSYS2):
 *   gcc -Wall -Wextra -std=c17 -D_POSIX_C_SOURCE=200809L source/socket-udp-unix.c -o socket-udp-unix
 */

#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

int main(void) {
    const char *host = "127.0.0.1";
    const char *port = "9000";

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;

    struct addrinfo *res = NULL;
    int gai_rc = getaddrinfo(host, port, &hints, &res);
    if (gai_rc != 0) {
        fprintf(stderr, "[ERROR] getaddrinfo failed: %s\n", gai_strerror(gai_rc));
        return 1;
    }

    int sockfd = -1;
    struct sockaddr_storage dest_addr;
    socklen_t dest_addr_len = 0;

    for (struct addrinfo *rp = res; rp != NULL; rp = rp->ai_next) {
        sockfd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sockfd >= 0 && rp->ai_addrlen <= sizeof(dest_addr)) {
            memcpy(&dest_addr, rp->ai_addr, rp->ai_addrlen);
            dest_addr_len = rp->ai_addrlen;
            break;
        }
        if (sockfd >= 0) {
            close(sockfd);
            sockfd = -1;
        }
    }

    freeaddrinfo(res);

    if (sockfd < 0) {
        perror("[ERROR] socket creation failed");
        return 1;
    }

    /* Set a 2-second receive timeout because UDP has no guaranteed delivery */
    struct timeval tv;
    tv.tv_sec = 2;
    tv.tv_usec = 0;
    setsockopt(sockfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    const char *msg = "PING udp\n";
    size_t msg_len = strlen(msg);

    ssize_t sent;
    do {
        sent = sendto(
            sockfd,
            msg,
            msg_len,
            0,
            (const struct sockaddr *)&dest_addr,
            dest_addr_len
        );
    } while (sent < 0 && errno == EINTR);

    if (sent < 0) {
        perror("[ERROR] sendto failed");
        close(sockfd);
        return 1;
    }
    printf("Sent %zd byte(s) to %s:%s\n", sent, host, port);

    char buf[512];
    struct sockaddr_storage peer_addr;
    socklen_t peer_addr_len = sizeof(peer_addr);

    ssize_t nread;
    do {
        nread = recvfrom(
            sockfd,
            buf,
            sizeof(buf) - 1,
            0,
            (struct sockaddr *)&peer_addr,
            &peer_addr_len
        );
    } while (nread < 0 && errno == EINTR);

    if (nread < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            printf("No UDP reply received within %ld seconds (datagram may be dropped or port closed).\n",
                   (long)tv.tv_sec);
        } else {
            perror("[ERROR] recvfrom failed");
            close(sockfd);
            return 1;
        }
    } else {
        buf[nread] = '\0';
        printf("Received %zd byte(s): %s\n", nread, buf);
    }

    if (close(sockfd) != 0) {
        perror("[ERROR] close failed");
        return 1;
    }

    return 0;
}