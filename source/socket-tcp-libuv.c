/*
 * socket-tcp-libuv.c
 *
 * Asynchronous TCP client built on libuv (uv_loop_t, uv_getaddrinfo,
 * uv_tcp_t, uv_tcp_connect, uv_write, uv_read_start, uv_close).
 *
 * Build example:
 *   gcc -Wall -Wextra -std=c17 source/socket-tcp-libuv.c -o socket-tcp-libuv -luv
 */

#include <uv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uv_tcp_t tcp;
    uv_connect_t connect_req;
    uv_write_t write_req;
    uv_buf_t write_buf;
    char http_req[256];
    int exit_code;
} tcp_client_ctx_t;

static void on_close(uv_handle_t *handle) {
    (void)handle;
}

static void fail_client(tcp_client_ctx_t *ctx, const char *stage, int status, int code) {
    fprintf(stderr, "[ERROR] %s failed: %s\n", stage, uv_strerror(status != 0 ? status : code));
    ctx->exit_code = 1;
    if (!uv_is_closing((uv_handle_t *)&ctx->tcp)) {
        uv_close((uv_handle_t *)&ctx->tcp, on_close);
    }
}

static void on_alloc_buffer(uv_handle_t *handle, size_t suggested_size, uv_buf_t *buf) {
    (void)handle;
    buf->base = malloc(suggested_size);
    buf->len = (buf->base != NULL) ? suggested_size : 0;
}

static void on_read(uv_stream_t *stream, ssize_t nread, const uv_buf_t *buf) {
    tcp_client_ctx_t *ctx = (tcp_client_ctx_t *)stream->data;

    if (nread > 0) {
        fwrite(buf->base, 1, (size_t)nread, stdout);
        fflush(stdout);
    } else if (nread == UV_EOF) {
        uv_close((uv_handle_t *)stream, on_close);
    } else if (nread < 0) {
        fail_client(ctx, "uv_read_start", (int)nread, 0);
    }

    if (buf->base != NULL) {
        free(buf->base);
    }
}

static void on_write(uv_write_t *req, int status) {
    tcp_client_ctx_t *ctx = (tcp_client_ctx_t *)req->data;
    if (status < 0) {
        fail_client(ctx, "uv_write", status, 0);
        return;
    }

    int rc = uv_read_start((uv_stream_t *)&ctx->tcp, on_alloc_buffer, on_read);
    if (rc < 0) {
        fail_client(ctx, "uv_read_start", rc, 0);
    }
}

static void on_connect(uv_connect_t *req, int status) {
    tcp_client_ctx_t *ctx = (tcp_client_ctx_t *)req->data;
    if (status < 0) {
        fail_client(ctx, "uv_tcp_connect", status, 0);
        return;
    }

    int len = snprintf(
        ctx->http_req,
        sizeof(ctx->http_req),
        "HEAD / HTTP/1.0\r\nHost: example.com\r\nConnection: close\r\n\r\n"
    );
    if (len < 0 || (size_t)len >= sizeof(ctx->http_req)) {
        fail_client(ctx, "snprintf", 0, UV_ENOBUFS);
        return;
    }

    ctx->write_buf = uv_buf_init(ctx->http_req, (unsigned int)len);
    ctx->write_req.data = ctx;

    int rc = uv_write(&ctx->write_req, (uv_stream_t *)&ctx->tcp, &ctx->write_buf, 1, on_write);
    if (rc < 0) {
        fail_client(ctx, "uv_write", rc, 0);
    }
}

static void on_resolved(uv_getaddrinfo_t *req, int status, struct addrinfo *res) {
    tcp_client_ctx_t *ctx = (tcp_client_ctx_t *)req->data;
    free(req);

    if (status < 0 || res == NULL) {
        if (res != NULL) {
            uv_freeaddrinfo(res);
        }
        fail_client(ctx, "uv_getaddrinfo", status != 0 ? status : UV_EAI_NONAME, 0);
        return;
    }

    ctx->connect_req.data = ctx;
    int rc = uv_tcp_connect(&ctx->connect_req, &ctx->tcp, res->ai_addr, on_connect);
    uv_freeaddrinfo(res);

    if (rc < 0) {
        fail_client(ctx, "uv_tcp_connect", rc, 0);
    }
}

int main(void) {
    uv_loop_t *loop = uv_default_loop();

    tcp_client_ctx_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.tcp.data = &ctx;

    int rc = uv_tcp_init(loop, &ctx.tcp);
    if (rc < 0) {
        fprintf(stderr, "[ERROR] uv_tcp_init failed: %s\n", uv_strerror(rc));
        return 1;
    }

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    uv_getaddrinfo_t *dns_req = malloc(sizeof(*dns_req));
    if (dns_req == NULL) {
        fprintf(stderr, "[ERROR] malloc failed\n");
        uv_close((uv_handle_t *)&ctx.tcp, on_close);
        uv_run(loop, UV_RUN_DEFAULT);
        return 1;
    }
    dns_req->data = &ctx;

    rc = uv_getaddrinfo(loop, dns_req, on_resolved, "example.com", "80", &hints);
    if (rc < 0) {
        free(dns_req);
        fail_client(&ctx, "uv_getaddrinfo", rc, 0);
    }

    uv_run(loop, UV_RUN_DEFAULT);
    uv_loop_close(loop);
    return ctx.exit_code;
}