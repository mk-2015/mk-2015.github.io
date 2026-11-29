/*
 * socket-tcp-windows.c
 *
 * Minimal TCP client using Windows Sockets 2 (Winsock2).
 * Resolves a host/port with getaddrinfo(), connects over SOCK_STREAM,
 * sends an HTTP/1.0 HEAD request, prints the response, and cleans up.
 *
 * Build examples:
 *   MinGW-w64 / MSYS2:
 *     gcc -Wall -Wextra -std=c17 source/socket-tcp-windows.c -o socket-tcp-windows.exe -lws2_32
 *   MSVC:
 *     cl /W4 /std:c17 source\socket-tcp-windows.c ws2_32.lib
 */

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const char *host = "example.com";
    const char *port = "80";

    /* Initialize Winsock 2.2 before calling any socket functions */
    WSADATA wsa_data;
    int wsa_rc = WSAStartup(MAKEWORD(2, 2), &wsa_data);
    if (wsa_rc != 0) {
        fprintf(stderr, "[ERROR] WSAStartup failed: %d\n", wsa_rc);
        return 1;
    }

    struct addrinfo hints;
    ZeroMemory(&hints, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    struct addrinfo *res = NULL;
    int gai_rc = getaddrinfo(host, port, &hints, &res);
    if (gai_rc != 0) {
        fprintf(stderr, "[ERROR] getaddrinfo failed: %s\n", gai_strerrorA(gai_rc));
        WSACleanup();
        return 1;
    }

    SOCKET sock = INVALID_SOCKET;
    for (struct addrinfo *rp = res; rp != NULL; rp = rp->ai_next) {
        sock = socket(rp->ai_family, rp->ai_socktype, rp->ai_protocol);
        if (sock == INVALID_SOCKET) {
            continue;
        }
        if (connect(sock, rp->ai_addr, (int)rp->ai_addrlen) == 0) {
            break;
        }
        closesocket(sock);
        sock = INVALID_SOCKET;
    }

    freeaddrinfo(res);

    if (sock == INVALID_SOCKET) {
        fprintf(stderr, "[ERROR] connect failed (WSA error %d)\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    const char *req =
        "HEAD / HTTP/1.0\r\n"
        "Host: example.com\r\n"
        "Connection: close\r\n"
        "\r\n";
    int req_len = (int)strlen(req);
    int sent_total = 0;

    while (sent_total < req_len) {
        int sent = send(sock, req + sent_total, req_len - sent_total, 0);
        if (sent == SOCKET_ERROR) {
            fprintf(stderr, "[ERROR] send failed (WSA error %d)\n", WSAGetLastError());
            closesocket(sock);
            WSACleanup();
            return 1;
        }
        sent_total += sent;
    }

    char buf[512];
    for (;;) {
        int nread = recv(sock, buf, (int)sizeof(buf) - 1, 0);
        if (nread > 0) {
            buf[nread] = '\0';
            printf("%s", buf);
        } else if (nread == 0) {
            /* Peer closed the connection cleanly */
            break;
        } else {
            fprintf(stderr, "\n[ERROR] recv failed (WSA error %d)\n", WSAGetLastError());
            closesocket(sock);
            WSACleanup();
            return 1;
        }
    }

    closesocket(sock);
    WSACleanup();
    return 0;
}