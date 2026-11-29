/*
 * socket-udp-windows.c
 *
 * Minimal UDP datagram client using Windows Sockets 2 (Winsock2).
 * Resolves a host/port with getaddrinfo(), creates a SOCK_DGRAM socket,
 * sends a datagram with sendto(), sets a receive timeout, and waits for a
 * reply with recvfrom().
 *
 * Build examples:
 *   MinGW-w64 / MSYS2:
 *     gcc -Wall -Wextra -std=c17 source/socket-udp-windows.c -o socket-udp-windows.exe -lws2_32
 *   MSVC:
 *     cl /W4 /std:c17 source\socket-udp-windows.c ws2_32.lib
 */

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const char *host = "127.0.0.1";
    const char *port = "9000";

    WSADATA wsa_data;
    int wsa_rc = WSAStartup(MAKEWORD(2, 2), &wsa_data);
    if (wsa_rc != 0) {
        fprintf(stderr, "[ERROR] WSAStartup failed: %d\n", wsa_rc);
        return 1;
    }

    struct addrinfo hints;
    ZeroMemory(&hints, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;

    struct addrinfo *res = NULL;
    int gai_rc = getaddrinfo(host, port, &hints, &res);
    if (gai_rc != 0) {
        fprintf(stderr, "[ERROR] getaddrinfo failed: %s\n", gai_strerrorA(gai_rc));
        WSACleanup();
        return 1;
    }

    SOCKET sock = INVALID_SOCKET;
    struct sockaddr_storage dest_addr;
    int dest_addr_len = 0;

    for (struct addrinfo *rp = res; rp != NULL; rp = rp->ai_next) {
        sock = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sock != INVALID_SOCKET && rp->ai_addrlen <= sizeof(dest_addr)) {
            memcpy(&dest_addr, rp->ai_addr, rp->ai_addrlen);
            dest_addr_len = (int)rp->ai_addrlen;
            break;
        }
        if (sock != INVALID_SOCKET) {
            closesocket(sock);
            sock = INVALID_SOCKET;
        }
    }

    freeaddrinfo(res);

    if (sock == INVALID_SOCKET) {
        fprintf(stderr, "[ERROR] socket creation failed (WSA error %d)\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    /* Set a 2000 ms receive timeout because UDP datagrams can be dropped */
    DWORD timeout_ms = 2000;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout_ms, sizeof(timeout_ms));

    const char *msg = "PING udp\n";
    int msg_len = (int)strlen(msg);

    int sent = sendto(
        sock,
        msg,
        msg_len,
        0,
        (const struct sockaddr *)&dest_addr,
        dest_addr_len
    );
    if (sent == SOCKET_ERROR) {
        fprintf(stderr, "[ERROR] sendto failed (WSA error %d)\n", WSAGetLastError());
        closesocket(sock);
        WSACleanup();
        return 1;
    }
    printf("Sent %d byte(s) to %s:%s\n", sent, host, port);

    char buf[512];
    struct sockaddr_storage peer_addr;
    int peer_addr_len = sizeof(peer_addr);

    int nread = recvfrom(
        sock,
        buf,
        (int)sizeof(buf) - 1,
        0,
        (struct sockaddr *)&peer_addr,
        &peer_addr_len
    );
    if (nread == SOCKET_ERROR) {
        int err = WSAGetLastError();
        if (err == WSAETIMEDOUT) {
            printf("No UDP reply received within %lu ms (datagram may be dropped or port closed).\n",
                   (unsigned long)timeout_ms);
        } else {
            fprintf(stderr, "[ERROR] recvfrom failed (WSA error %d)\n", err);
            closesocket(sock);
            WSACleanup();
            return 1;
        }
    } else {
        buf[nread] = '\0';
        printf("Received %d byte(s): %s\n", nread, buf);
    }

    closesocket(sock);
    WSACleanup();
    return 0;
}