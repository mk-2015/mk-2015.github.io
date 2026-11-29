/*
 * socket-tcp-unix.c
 *
 * Minimal TCP client using POSIX / UNIX / Linux sockets.
 * Resolves a host/port with getaddrinfo(), connects over SOCK_STREAM,
 * sends an HTTP/1.0 HEAD request, prints the response, and closes the socket.
 *
 * Build example (Linux / BSD / MSYS2):
 *   gcc -Wall -Wextra -std=c17 -D_POSIX_C_SOURCE=200809L source/socket-tcp-unix.c -o socket-tcp-unix
 */

#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

int main(void) {
    const char *host = "example.com";
    const char *port = "80";

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *res = NULL;
    int gai_rc = getaddrinfo(host, port, &hints, &res);
    if (gai_rc != 0) {
        fprintf(stderr, "[ERROR] getaddrinfo failed: %s\n", gai_strerror(gai_rc));
        return 1;
    }

    int sockfd = -1;
    for (struct addrinfo *rp = res; rp != NULL; rp = rp->ai_next) {
        sockfd = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sockfd < 0) {
            continue;
        }
        if (connect(sockfd, rp->ai_addr, rp->ai_addrlen) == 0) {
            break;
        }
        close(sockfd);
        sockfd = -1;
    }

    freeaddrinfo(res);

    if (sockfd < 0) {
        perror("[ERROR] connect failed");
        return 1;
    }

    const char *req =
        "HEAD / HTTP/1.0\r\n"
        "Host: example.com\r\n"
        "Connection: close\r\n"
        "\r\n";
    size_t req_len = strlen(req);
    size_t sent_total = 0;

    while (sent_total < req_len) {
        ssize_t sent = send(sockfd, req + sent_total, req_len - sent_total, 0);
        if (sent < 0) {
            if (errno == EINTR) {
                continue;
            }
            perror("[ERROR] send failed");
            close(sockfd);
            return 1;
        }
        if (sent == 0) {
            fprintf(stderr, "[ERROR] send returned 0\n");
            close(sockfd);
            return 1;
        }
        sent_total += (size_t)sent;
    }

    char buf[512];
    for (;;) {
        ssize_t nread = recv(sockfd, buf, sizeof(buf) - 1, 0);
        if (nread > 0) {
            buf[nread] = '\0';
            fputs(buf, stdout);
        } else if (nread == 0) {
            /* Peer closed the connection cleanly */
            break;
        } else {
            if (errno == EINTR) {
                continue;
            }
            perror("[ERROR] recv failed");
            close(sockfd);
            return 1;
        }
    }

    if (close(sockfd) != 0) {
        perror("[ERROR] close failed");
        return 1;
    }

    return 0;
}