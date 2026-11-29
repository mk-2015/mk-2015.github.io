/*
 * socket-udp-libuv.c
 *
 * Asynchronous UDP datagram client built on libuv (uv_loop_t, uv_getaddrinfo,
 * uv_udp_t, uv_udp_send, uv_udp_recv_start, uv_close, uv_run).
 *
 * Build example:
 *   gcc -Wall -Wextra -std=c17 source/socket-udp-libuv.c -o socket-udp-libuv -luv
 */

#include <uv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uv_udp_t udp;
    uv_udp_send_t send_req;
    uv_timer_t timeout_timer;
    uv_buf_t send_buf;
    char payload[64];
    int exit_code;
    int got_reply;
} udp_client_ctx_t;

static void on_close(uv_handle_t *handle) {
    (void)handle;
}

static void close_all(udp_client_ctx_t *ctx) {
    if (!uv_is_closing((uv_handle_t *)&ctx->timeout_timer)) {
        uv_timer_stop(&ctx->timeout_timer);
        uv_close((uv_handle_t *)&ctx->timeout_timer, on_close);
    }
    if (!uv_is_closing((uv_handle_t *)&ctx->udp)) {
        uv_udp_recv_stop(&ctx->udp);
        uv_close((uv_handle_t *)&ctx->udp, on_close);
    }
}

static void fail_client(udp_client_ctx_t *ctx, const char *stage, int status) {
    fprintf(stderr, "[ERROR] %s failed: %s\n", stage, uv_strerror(status));
    ctx->exit_code = 1;
    close_all(ctx);
}

static void on_timeout(uv_timer_t *timer) {
    udp_client_ctx_t *ctx = (udp_client_ctx_t *)timer->data;
    if (!ctx->got_reply) {
        printf("No UDP reply received within 2000 ms.\n");
    }
    close_all(ctx);
}

static void on_alloc_buffer(uv_handle_t *handle, size_t suggested_size, uv_buf_t *buf) {
    (void)handle;
    buf->base = malloc(suggested_size);
    buf->len = (buf->base != NULL) ? suggested_size : 0;
}

static void on_udp_recv(
    uv_udp_t *handle,
    ssize_t nread,
    const uv_buf_t *buf,
    const struct sockaddr *addr,
    unsigned flags
) {
    (void)addr;
    (void)flags;
    udp_client_ctx_t *ctx = (udp_client_ctx_t *)handle->data;

    if (nread > 0) {
        ctx->got_reply = 1;
        printf("Received %zd byte(s): ", nread);
        fwrite(buf->base, 1, (size_t)nread, stdout);
        if (buf->base[nread - 1] != '\n') {
            putchar('\n');
        }
        fflush(stdout);
        close_all(ctx);
    } else if (nread < 0) {
        fail_client(ctx, "uv_udp_recv_start", (int)nread);
    }

    if (buf->base != NULL) {
        free(buf->base);
    }
}

static void on_udp_send(uv_udp_send_t *req, int status) {
    udp_client_ctx_t *ctx = (udp_client_ctx_t *)req->data;
    if (status < 0) {
        fail_client(ctx, "uv_udp_send", status);
        return;
    }

    int rc = uv_udp_recv_start(&ctx->udp, on_alloc_buffer, on_udp_recv);
    if (rc < 0) {
        fail_client(ctx, "uv_udp_recv_start", rc);
        return;
    }

    rc = uv_timer_start(&ctx->timeout_timer, on_timeout, 2000, 0);
    if (rc < 0) {
        fail_client(ctx, "uv_timer_start", rc);
    }
}

static void on_resolved(uv_getaddrinfo_t *req, int status, struct addrinfo *res) {
    udp_client_ctx_t *ctx = (udp_client_ctx_t *)req->data;
    free(req);

    if (status < 0 || res == NULL) {
        if (res != NULL) {
            uv_freeaddrinfo(res);
        }
        fail_client(ctx, "uv_getaddrinfo", status != 0 ? status : UV_EAI_NONAME);
        return;
    }

    snprintf(ctx->payload, sizeof(ctx->payload), "PING udp\n");
    ctx->send_buf = uv_buf_init(ctx->payload, (unsigned int)strlen(ctx->payload));
    ctx->send_req.data = ctx;

    int rc = uv_udp_send(&ctx->send_req, &ctx->udp, &ctx->send_buf, 1, res->ai_addr, on_udp_send);
    uv_freeaddrinfo(res);

    if (rc < 0) {
        fail_client(ctx, "uv_udp_send", rc);
    }
}

int main(void) {
    uv_loop_t *loop = uv_default_loop();

    udp_client_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.udp.data = &ctx;
    ctx.timeout_timer.data = &ctx;

    int rc = uv_udp_init(loop, &ctx.udp);
    if (rc < 0) {
        fprintf(stderr, "[ERROR] uv_udp_init failed: %s\n", uv_strerror(rc));
        return 1;
    }

    rc = uv_timer_init(loop, &ctx.timeout_timer);
    if (rc < 0) {
        fprintf(stderr, "[ERROR] uv_timer_init failed: %s\n", uv_strerror(rc));
        uv_close((uv_handle_t *)&ctx.udp, on_close);
        uv_run(loop, UV_RUN_DEFAULT);
        return 1;
    }

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;

    uv_getaddrinfo_t *dns_req = malloc(sizeof(*dns_req));
    if (dns_req == NULL) {
        fprintf(stderr, "[ERROR] malloc failed\n");
        close_all(&ctx);
        uv_run(loop, UV_RUN_DEFAULT);
        return 1;
    }
    dns_req->data = &ctx;

    rc = uv_getaddrinfo(loop, dns_req, on_resolved, "127.0.0.1", "9000", &hints);
    if (rc < 0) {
        free(dns_req);
        fail_client(&ctx, "uv_getaddrinfo", rc);
    }

    uv_run(loop, UV_RUN_DEFAULT);
    uv_loop_close(loop);
    return ctx.exit_code;
}