/* Native WebSocket client (RFC 6455) for ws:// URLs.
 *
 * The package client already owns the socket helpers, so the client reuses
 * them: connect, a blocking send-all, and select-based reads. Frames are masked
 * as required for clients; ping/pong and close are handled here, and fragmented
 * data frames are reassembled before they reach the VM. wss:// is reported as
 * unavailable until a TLS transport is wired in. */

#include <time.h>

#define WS_MAX_MESSAGE (8u * 1024u * 1024u)
#define WS_MAX_HEADER 16384u

typedef struct {
    int used;
    int connected;
    int transport; /* 0 = raw socket (ws://), 1 = WinHTTP (wss://) */
    PkgSocket fd;
#ifdef _WIN32
    HINTERNET session;
    HINTERNET connection;
    HINTERNET ws;
#endif
    char url[PKG_PATH_MAX];
    char last_error[256];
} WsConn;

static WsConn ws_conns[16];
static int ws_next_handle = 1;
static int ws_seeded = 0;

static unsigned long long ws_now_ms(void) {
#ifdef _WIN32
    return (unsigned long long)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000ull + (unsigned long long)(ts.tv_nsec / 1000000);
#endif
}

static void ws_seed(void) {
    if (ws_seeded) return;
    srand((unsigned)time(NULL));
    ws_seeded = 1;
}

static WsConn *ws_lookup(int handle) {
    if (handle <= 0 || handle > 16) return NULL;
    return ws_conns[handle - 1].used ? &ws_conns[handle - 1] : NULL;
}

static int ws_parse_url(const char *url, PkgUrl *out) {
    const char *rest;
    const char *slash;
    size_t host_len;
    memset(out, 0, sizeof *out);
    if (strncmp(url, "ws://", 5) == 0) {
        out->https = 0;
        rest = url + 5;
        snprintf(out->port, sizeof out->port, "80");
    } else if (strncmp(url, "wss://", 6) == 0) {
        out->https = 1;
        rest = url + 6;
        snprintf(out->port, sizeof out->port, "443");
    } else {
        return 0;
    }
    slash = strchr(rest, '/');
    host_len = slash ? (size_t)(slash - rest) : strlen(rest);
    if (!host_len || host_len >= sizeof out->host) return 0;
    memcpy(out->host, rest, host_len);
    out->host[host_len] = '\0';
    {
        char *colon = strrchr(out->host, ':');
        if (colon && !strchr(colon, ']')) {
            *colon = '\0';
            snprintf(out->port, sizeof out->port, "%s", colon + 1);
        }
    }
    snprintf(out->path, sizeof out->path, "%s", slash ? slash : "/");
    return out->host[0] != '\0';
}

static int ws_wait_readable(PkgSocket fd, int timeout_ms) {
    fd_set rf;
    struct timeval tv;
    FD_ZERO(&rf);
    FD_SET(fd, &rf);
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;
#ifdef _WIN32
    return select(0, &rf, NULL, NULL, &tv) > 0;
#else
    return select(fd + 1, &rf, NULL, NULL, &tv) > 0;
#endif
}

/* Returns 1 when all bytes arrived, 0 on timeout/close/error. */
static int ws_read_exact(PkgSocket fd, unsigned char *buf, size_t len,
                         int timeout_ms, int *closed, char *err, size_t cap) {
    size_t got = 0;
    unsigned long long deadline = ws_now_ms() + (unsigned long long)timeout_ms;
    if (closed) *closed = 0;
    while (got < len) {
        int rc;
        unsigned long long now = ws_now_ms();
        int wait_ms = now >= deadline ? 0 : (int)(deadline - now);
        if (!ws_wait_readable(fd, wait_ms)) {
            snprintf(err, cap, "NET_WS_TIMEOUT: websocket read timed out");
            return 0;
        }
        rc = recv(fd, (char *)buf + got, (int)(len - got), 0);
        if (rc == 0) {
            if (closed) *closed = 1;
            snprintf(err, cap, "NET_WS_CLOSED: websocket closed by peer");
            return 0;
        }
        if (rc < 0) {
#ifdef _WIN32
            int code = WSAGetLastError();
            if (code == WSAEWOULDBLOCK || code == WSAEINTR) continue;
#else
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) continue;
#endif
            snprintf(err, cap, "NET_WS_IO: websocket read failed");
            return 0;
        }
        got += (size_t)rc;
    }
    return 1;
}

/* ── SHA-1 and base64 for the handshake ─────────────────────────────────── */

static void ws_sha1(const unsigned char *data, size_t len, unsigned char out[20]) {
    uint32_t h[5] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u};
    uint64_t bits = (uint64_t)len * 8u;
    size_t total = ((len + 8u) / 64u + 1u) * 64u;
    unsigned char *buf = (unsigned char *)calloc(total, 1);
    size_t off;
    if (!buf) return;
    memcpy(buf, data, len);
    buf[len] = 0x80u;
    for (off = 0; off < 8; ++off) buf[total - 1 - off] = (unsigned char)(bits >> (8 * off));
    for (off = 0; off < total; off += 64) {
        uint32_t w[80];
        uint32_t a, b, c, d, e;
        int i;
        for (i = 0; i < 16; ++i)
            w[i] = ((uint32_t)buf[off + 4 * i] << 24) | ((uint32_t)buf[off + 4 * i + 1] << 16) |
                   ((uint32_t)buf[off + 4 * i + 2] << 8) | (uint32_t)buf[off + 4 * i + 3];
        for (i = 16; i < 80; ++i) {
            uint32_t v = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
            w[i] = (v << 1) | (v >> 31);
        }
        a = h[0]; b = h[1]; c = h[2]; d = h[3]; e = h[4];
        for (i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | ((~b) & d); k = 0x5a827999u; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ed9eba1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdcu; }
            else { f = b ^ c ^ d; k = 0xca62c1d6u; }
            {
                uint32_t temp = ((a << 5) | (a >> 27)) + f + e + k + w[i];
                e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = temp;
            }
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (off = 0; off < 5; ++off) {
        out[4 * off] = (unsigned char)(h[off] >> 24);
        out[4 * off + 1] = (unsigned char)(h[off] >> 16);
        out[4 * off + 2] = (unsigned char)(h[off] >> 8);
        out[4 * off + 3] = (unsigned char)h[off];
    }
    free(buf);
}

static void ws_base64(const unsigned char *data, size_t len, char *out, size_t cap) {
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i, w = 0;
    for (i = 0; i + 2 < len; i += 3) {
        uint32_t v = ((uint32_t)data[i] << 16) | ((uint32_t)data[i + 1] << 8) | data[i + 2];
        if (w + 5 > cap) break;
        out[w++] = table[(v >> 18) & 63];
        out[w++] = table[(v >> 12) & 63];
        out[w++] = table[(v >> 6) & 63];
        out[w++] = table[v & 63];
    }
    if (i < len && w + 5 <= cap) {
        uint32_t v = (uint32_t)data[i] << 16;
        if (i + 1 < len) v |= (uint32_t)data[i + 1] << 8;
        out[w++] = table[(v >> 18) & 63];
        out[w++] = table[(v >> 12) & 63];
        out[w++] = i + 1 < len ? table[(v >> 6) & 63] : '=';
        out[w++] = '=';
    }
    out[w] = '\0';
}

static int ws_header_value(const char *headers, const char *name, char *out, size_t cap) {
    size_t name_len = strlen(name);
    const char *p = headers;
    while (p && *p) {
        const char *line_end = strstr(p, "\r\n");
        const char *colon;
        if (!line_end) break;
        colon = memchr(p, ':', (size_t)(line_end - p));
        if (colon && (size_t)(colon - p) == name_len) {
            size_t i;
            int same = 1;
            for (i = 0; i < name_len; ++i)
                if (tolower((unsigned char)p[i]) != tolower((unsigned char)name[i])) { same = 0; break; }
            if (same) {
                const char *v = colon + 1;
                const char *end = line_end;
                while (v < end && (*v == ' ' || *v == '\t')) v++;
                while (end > v && (end[-1] == ' ' || end[-1] == '\t')) end--;
                if ((size_t)(end - v) >= cap) return 0;
                memcpy(out, v, (size_t)(end - v));
                out[end - v] = '\0';
                return 1;
            }
        }
        p = line_end + 2;
    }
    return 0;
}

static int ws_handshake(PkgSocket fd, const PkgUrl *url, const char *token,
                        char *err, size_t cap) {
    unsigned char key_raw[16];
    char key[32], accept_expected[32], request[1024], response[WS_MAX_HEADER];
    char accept_got[128];
    size_t used = 0;
    int i;
    static const char guid[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

    ws_seed();
    for (i = 0; i < 16; ++i) key_raw[i] = (unsigned char)(rand() & 0xff);
    ws_base64(key_raw, sizeof key_raw, key, sizeof key);
    snprintf(request, sizeof request,
             "GET %s HTTP/1.1\r\nHost: %s:%s\r\nUpgrade: websocket\r\n"
             "Connection: Upgrade\r\nSec-WebSocket-Key: %s\r\n"
             "Sec-WebSocket-Version: 13\r\n",
             url->path, url->host, url->port, key);
    if (token && *token) {
        size_t n = strlen(request);
        snprintf(request + n, sizeof request - n, "Authorization: Bearer %s\r\n", token);
    }
    {
        size_t n = strlen(request);
        snprintf(request + n, sizeof request - n, "\r\n");
    }
    if (!pk_send_all(fd, request, strlen(request), err, cap)) return 0;
    while (used + 1 < sizeof response) {
        int rc;
        if (!ws_wait_readable(fd, 5000)) {
            snprintf(err, cap, "NET_WS_TIMEOUT: handshake timed out");
            return 0;
        }
        /* One byte at a time: a server may pipeline its first frame right after
           the 101 response, and those bytes must stay in the socket. */
        rc = recv(fd, response + used, 1, 0);
        if (rc <= 0) {
            snprintf(err, cap, "NET_WS_CLOSED: handshake closed by peer");
            return 0;
        }
        used += (size_t)rc;
        response[used] = '\0';
        if (strstr(response, "\r\n\r\n")) break;
    }
    if (!strstr(response, "\r\n\r\n")) {
        snprintf(err, cap, "NET_WS_HANDSHAKE: response headers are too large");
        return 0;
    }
    if (strncmp(response, "HTTP/1.1 101", 12) != 0 && strncmp(response, "HTTP/1.0 101", 12) != 0) {
        snprintf(err, cap, "NET_WS_HANDSHAKE: server did not switch protocols");
        return 0;
    }
    {
        char combined[128];
        unsigned char digest[20];
        snprintf(combined, sizeof combined, "%s%s", key, guid);
        ws_sha1((const unsigned char *)combined, strlen(combined), digest);
        ws_base64(digest, sizeof digest, accept_expected, sizeof accept_expected);
    }
    if (!ws_header_value(response, "Sec-WebSocket-Accept", accept_got, sizeof accept_got) ||
        strcmp(accept_got, accept_expected) != 0) {
        snprintf(err, cap, "NET_WS_HANDSHAKE: invalid Sec-WebSocket-Accept");
        return 0;
    }
    return 1;
}

/* ── frames ─────────────────────────────────────────────────────────────── */

static int ws_send_frame(PkgSocket fd, int opcode, const unsigned char *data,
                         size_t len, char *err, size_t cap) {
    unsigned char header[14];
    size_t header_len = 0;
    unsigned char mask[4];
    unsigned char *payload;
    size_t i;
    int rc;
    ws_seed();
    header[0] = (unsigned char)(0x80 | (opcode & 0x0f));
    if (len < 126) {
        header[1] = (unsigned char)(0x80 | len);
        header_len = 2;
    } else if (len <= 0xffffu) {
        header[1] = 0x80 | 126;
        header[2] = (unsigned char)(len >> 8);
        header[3] = (unsigned char)(len & 0xff);
        header_len = 4;
    } else {
        uint64_t v = (uint64_t)len;
        header[1] = 0x80 | 127;
        for (i = 0; i < 8; ++i) header[2 + i] = (unsigned char)(v >> (56 - 8 * i));
        header_len = 10;
    }
    for (i = 0; i < 4; ++i) mask[i] = (unsigned char)(rand() & 0xff);
    memcpy(header + header_len, mask, 4);
    header_len += 4;
    payload = (unsigned char *)malloc(len ? len : 1);
    if (!payload) {
        snprintf(err, cap, "NET_WS_IO: out of memory");
        return 0;
    }
    for (i = 0; i < len; ++i) payload[i] = (unsigned char)(data[i] ^ mask[i & 3]);
    rc = pk_send_all(fd, (const char *)header, header_len, err, cap) &&
         (len == 0 || pk_send_all(fd, (const char *)payload, len, err, cap));
    free(payload);
    return rc;
}

typedef struct {
    unsigned char *data;
    size_t len;
    size_t cap;
} WsBuf;

static int ws_buf_append(WsBuf *buf, const unsigned char *data, size_t len) {
    if (buf->len + len > WS_MAX_MESSAGE) return 0;
    if (buf->len + len > buf->cap) {
        size_t cap = buf->cap ? buf->cap : 256;
        unsigned char *next;
        while (cap < buf->len + len) cap *= 2;
        next = (unsigned char *)realloc(buf->data, cap);
        if (!next) return 0;
        buf->data = next;
        buf->cap = cap;
    }
    memcpy(buf->data + buf->len, data, len);
    buf->len += len;
    return 1;
}

/* Reads one complete message. Returns 1 with data (or no data on timeout when
   *out is NULL), 0 on error. */
static int ws_recv_message(PkgSocket fd, int timeout_ms, unsigned char **out,
                           size_t *out_len, int *closed, char *err, size_t cap) {
    WsBuf buf = {0};
    unsigned char header[2], ext[8], mask[4];
    int first = 1, fin = 0, opcode = 0;
    if (out) *out = NULL;
    if (out_len) *out_len = 0;
    if (closed) *closed = 0;
    for (;;) {
        size_t len = 0, i;
        unsigned char *payload;
        int masked;
        if (!ws_wait_readable(fd, timeout_ms)) {
            free(buf.data);
            return 1; /* timeout: no message */
        }
        if (!ws_read_exact(fd, header, 2, timeout_ms, closed, err, cap)) {
            free(buf.data);
            return 0;
        }
        fin = (header[0] & 0x80) != 0;
        opcode = header[0] & 0x0f;
        masked = (header[1] & 0x80) != 0;
        len = header[1] & 0x7f;
        if (len == 126) {
            if (!ws_read_exact(fd, ext, 2, timeout_ms, closed, err, cap)) { free(buf.data); return 0; }
            len = ((size_t)ext[0] << 8) | ext[1];
        } else if (len == 127) {
            uint64_t v = 0;
            if (!ws_read_exact(fd, ext, 8, timeout_ms, closed, err, cap)) { free(buf.data); return 0; }
            for (i = 0; i < 8; ++i) v = (v << 8) | ext[i];
            if (v > WS_MAX_MESSAGE) {
                snprintf(err, cap, "NET_WS_TOO_LARGE: frame exceeds the native limit");
                free(buf.data);
                return 0;
            }
            len = (size_t)v;
        }
        if (masked && !ws_read_exact(fd, mask, 4, timeout_ms, closed, err, cap)) {
            free(buf.data);
            return 0;
        }
        if (len > WS_MAX_MESSAGE) {
            snprintf(err, cap, "NET_WS_TOO_LARGE: frame exceeds the native limit");
            free(buf.data);
            return 0;
        }
        payload = (unsigned char *)malloc(len ? len : 1);
        if (!payload) {
            snprintf(err, cap, "NET_WS_IO: out of memory");
            free(buf.data);
            return 0;
        }
        if (len && !ws_read_exact(fd, payload, len, timeout_ms, closed, err, cap)) {
            free(payload);
            free(buf.data);
            return 0;
        }
        if (masked) for (i = 0; i < len; ++i) payload[i] ^= mask[i & 3];
        if (opcode == 0x8) { /* close */
            ws_send_frame(fd, 0x8, payload, len < 125 ? len : 0, err, cap);
            free(payload);
            free(buf.data);
            if (closed) *closed = 1;
            return 1;
        }
        if (opcode == 0x9) { /* ping */
            ws_send_frame(fd, 0xA, payload, len, err, cap);
            free(payload);
            continue;
        }
        if (opcode == 0xA) { /* pong */
            free(payload);
            continue;
        }
        if (opcode == 0x0 && !first) {
            if (!ws_buf_append(&buf, payload, len)) {
                snprintf(err, cap, "NET_WS_TOO_LARGE: message exceeds the native limit");
                free(payload);
                free(buf.data);
                return 0;
            }
        } else if (opcode == 0x1 || opcode == 0x2) {
            if (!first) {
                snprintf(err, cap, "NET_WS_PROTOCOL: new data frame before the previous one finished");
                free(payload);
                free(buf.data);
                return 0;
            }
            first = 0;
            if (!ws_buf_append(&buf, payload, len)) {
                snprintf(err, cap, "NET_WS_TOO_LARGE: message exceeds the native limit");
                free(payload);
                free(buf.data);
                return 0;
            }
        } else {
            snprintf(err, cap, "NET_WS_PROTOCOL: unknown websocket opcode");
            free(payload);
            free(buf.data);
            return 0;
        }
        free(payload);
        if (fin) break;
    }
    if (out) *out = buf.data;
    else free(buf.data);
    if (out_len) *out_len = buf.len;
    return 1;
}

/* ── public entry points used by mellowrt_net.inc ───────────────────────── */

#ifdef _WIN32
static int ws_loopback_host(const char *host) {
    return strcmp(host, "127.0.0.1") == 0 || strcmp(host, "localhost") == 0 ||
           strcmp(host, "::1") == 0;
}

static int ws_connect_wss(const PkgUrl *url, const char *token, int timeout_s,
                          WsConn *conn, char *err, size_t cap) {
    wchar_t *host = NULL, *path = NULL, *headers = NULL;
    HINTERNET session = NULL, connection = NULL, request = NULL, ws = NULL;
    int seconds = timeout_s > 0 ? timeout_s : 10;
    int ok = 0;
    if (!pk_winhttp_load(err, cap)) return 0;
    if (!pk_winhttp.set_option || !pk_winhttp.ws_upgrade || !pk_winhttp.ws_send ||
        !pk_winhttp.ws_receive || !pk_winhttp.ws_close) {
        snprintf(err, cap, "NET_WS_TLS_UNAVAILABLE: WinHTTP WebSocket is not available");
        return 0;
    }
    host = pk_wide_from_utf8(url->host);
    path = pk_wide_from_utf8(url->path);
    if (!host || !path) {
        snprintf(err, cap, "NET_WS_IO: out of memory");
        goto done;
    }
    if (token && *token) {
        PkgBuf value = {0};
        pk_buf_puts(&value, "Authorization: Bearer ");
        pk_buf_puts(&value, token);
        pk_buf_puts(&value, "\r\n");
        headers = pk_wide_from_utf8(value.ptr);
        pk_buf_free(&value);
        if (!headers) {
            snprintf(err, cap, "NET_WS_IO: out of memory");
            goto done;
        }
    }
    session = pk_winhttp.open(L"MellowWS", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        snprintf(err, cap, "NET_WS_CONNECT: WinHTTP session open failed");
        goto done;
    }
    pk_winhttp.set_timeouts(session, seconds * 1000, seconds * 1000,
                            seconds * 1000, seconds * 1000);
    connection = pk_winhttp.connect(session, host, (INTERNET_PORT)atoi(url->port), 0);
    if (!connection) {
        snprintf(err, cap, "NET_WS_CONNECT: WinHTTP connect failed");
        goto done;
    }
    request = pk_winhttp.open_request(connection, L"GET", path, NULL, WINHTTP_NO_REFERER,
                                      WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request) {
        snprintf(err, cap, "NET_WS_CONNECT: WinHTTP request open failed");
        goto done;
    }
    if (!pk_winhttp.set_option(request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0)) {
        snprintf(err, cap, "NET_WS_HANDSHAKE: WinHTTP upgrade option failed");
        goto done;
    }
    if (headers)
        pk_winhttp.add_headers(request, headers, (DWORD)-1,
                               WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    {
        const char *insecure = getenv("MELLOW_WS_INSECURE");
        if (insecure && *insecure && strcmp(insecure, "0") != 0 && ws_loopback_host(url->host)) {
            DWORD flags = SECURITY_FLAG_IGNORE_UNKNOWN_CA |
                          SECURITY_FLAG_IGNORE_CERT_CN_INVALID |
                          SECURITY_FLAG_IGNORE_CERT_DATE_INVALID |
                          SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
            pk_winhttp.set_option(request, WINHTTP_OPTION_SECURITY_FLAGS, &flags, sizeof flags);
        }
    }
    if (!pk_winhttp.send(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0) ||
        !pk_winhttp.receive(request, NULL)) {
        snprintf(err, cap, "NET_WS_HANDSHAKE: WinHTTP upgrade failed");
        goto done;
    }
    ws = pk_winhttp.ws_upgrade(request, 0);
    if (!ws) {
        snprintf(err, cap, "NET_WS_HANDSHAKE: WinHTTP websocket upgrade failed");
        goto done;
    }
    pk_winhttp.close(request);
    request = NULL;
    memset(conn, 0, sizeof *conn);
    conn->used = 1;
    conn->connected = 1;
    conn->transport = 1;
    conn->session = session;
    conn->connection = connection;
    conn->ws = ws;
    snprintf(conn->url, sizeof conn->url, "wss://%s%s", url->host, url->path);
    session = connection = ws = NULL;
    ok = 1;
done:
    if (request) pk_winhttp.close(request);
    if (ws) pk_winhttp.close(ws);
    if (connection) pk_winhttp.close(connection);
    if (session) pk_winhttp.close(session);
    free(headers);
    free(path);
    free(host);
    return ok;
}
#endif /* _WIN32 */

int mellowrt_ws_connect(const char *url, const char *token, int timeout_s,
                        char *err, size_t cap) {
    PkgUrl parsed;
    PkgSocket fd;
    int handle = 0;
    int previous_timeout;
    if (!url || !ws_parse_url(url, &parsed)) {
        snprintf(err, cap, "NET_WS_URL: websocket url must start with ws:// or wss://");
        return 0;
    }
    for (handle = 1; handle <= 16; ++handle)
        if (!ws_conns[handle - 1].used) break;
    if (handle > 16) {
        snprintf(err, cap, "NET_WS_LIMIT: too many open websocket connections");
        return 0;
    }
    if (parsed.https) {
#ifdef _WIN32
        if (!ws_connect_wss(&parsed, token, timeout_s, &ws_conns[handle - 1], err, cap))
            return 0;
        snprintf(ws_conns[handle - 1].url, sizeof ws_conns[handle - 1].url, "%s", url);
        return handle;
#else
        snprintf(err, cap, "NET_WS_TLS_UNAVAILABLE: wss:// needs a TLS transport");
        return 0;
#endif
    }
    previous_timeout = pk_net_timeout_override;
    pk_net_timeout_override = timeout_s > 0 ? timeout_s : 0;
    fd = pk_net_connect(parsed.host, parsed.port, err, cap);
    pk_net_timeout_override = previous_timeout;
    if (fd == PKG_INVALID_SOCKET) return 0;
    if (!ws_handshake(fd, &parsed, token, err, cap)) {
        pk_socket_close(fd);
        return 0;
    }
    memset(&ws_conns[handle - 1], 0, sizeof ws_conns[handle - 1]);
    ws_conns[handle - 1].used = 1;
    ws_conns[handle - 1].connected = 1;
    ws_conns[handle - 1].fd = fd;
    snprintf(ws_conns[handle - 1].url, sizeof ws_conns[handle - 1].url, "%s", url);
    (void)timeout_s;
    return handle;
}

int mellowrt_ws_send(int handle, const unsigned char *data, size_t len,
                     char *err, size_t cap) {
    WsConn *conn = ws_lookup(handle);
    if (!conn || !conn->connected) {
        snprintf(err, cap, "NET_WS_STATE: connection is not open");
        return 0;
    }
    if (conn->transport == 1) {
#ifdef _WIN32
        DWORD rc = pk_winhttp.ws_send(conn->ws, WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
                                      (PVOID)data, (DWORD)len);
        if (rc != ERROR_SUCCESS) {
            snprintf(err, cap, "NET_WS_IO: WinHTTP send failed");
            conn->connected = 0;
            snprintf(conn->last_error, sizeof conn->last_error, "%s", err);
            return 0;
        }
        return 1;
#else
        snprintf(err, cap, "NET_WS_TLS_UNAVAILABLE: wss:// needs a TLS transport");
        return 0;
#endif
    }
    if (!ws_send_frame(conn->fd, 0x2, data, len, err, cap)) {
        conn->connected = 0;
        snprintf(conn->last_error, sizeof conn->last_error, "%s", err);
        return 0;
    }
    return 1;
}

int mellowrt_ws_recv(int handle, double timeout_s, unsigned char **out,
                     size_t *out_len, int *closed, char *err, size_t cap) {
    WsConn *conn = ws_lookup(handle);
    int ms;
    if (!conn || !conn->connected) {
        snprintf(err, cap, "NET_WS_STATE: connection is not open");
        return 0;
    }
    if (timeout_s < 0.0) timeout_s = 0.0;
    if (timeout_s > 120.0) timeout_s = 120.0;
    ms = (int)(timeout_s * 1000.0);
    if (conn->transport == 1) {
#ifdef _WIN32
        WsBuf buf = {0};
        unsigned char chunk[8192];
        for (;;) {
            DWORD got = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
            DWORD rc = pk_winhttp.ws_receive(conn->ws, chunk, (DWORD)sizeof chunk, &got, &type);
            if (rc != ERROR_SUCCESS) {
                snprintf(err, cap, "NET_WS_IO: WinHTTP receive failed");
                free(buf.data);
                conn->connected = 0;
                snprintf(conn->last_error, sizeof conn->last_error, "%s", err);
                return 0;
            }
            if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
                free(buf.data);
                if (closed) *closed = 1;
                conn->connected = 0;
                return 1;
            }
            if (!ws_buf_append(&buf, chunk, (size_t)got)) {
                snprintf(err, cap, "NET_WS_TOO_LARGE: message exceeds the native limit");
                free(buf.data);
                return 0;
            }
            if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE ||
                type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE)
                break;
            /* Fragments are accumulated until the complete-message type. */
        }
        if (out) *out = buf.data;
        else free(buf.data);
        if (out_len) *out_len = buf.len;
        return 1;
#else
        snprintf(err, cap, "NET_WS_TLS_UNAVAILABLE: wss:// needs a TLS transport");
        return 0;
#endif
    }
    if (!ws_recv_message(conn->fd, ms, out, out_len, closed, err, cap)) {
        conn->connected = 0;
        snprintf(conn->last_error, sizeof conn->last_error, "%s", err);
        return 0;
    }
    if (closed && *closed) conn->connected = 0;
    return 1;
}

int mellowrt_ws_close(int handle, char *err, size_t cap) {
    WsConn *conn = ws_lookup(handle);
    if (!conn) {
        snprintf(err, cap, "NET_WS_STATE: unknown connection");
        return 0;
    }
    if (conn->transport == 1) {
#ifdef _WIN32
        if (conn->connected && pk_winhttp.ws_close)
            pk_winhttp.ws_close(conn->ws, 1000, NULL, 0);
        if (conn->ws) pk_winhttp.close(conn->ws);
        if (conn->connection) pk_winhttp.close(conn->connection);
        if (conn->session) pk_winhttp.close(conn->session);
        conn->ws = conn->connection = conn->session = NULL;
        conn->connected = 0;
        return 1;
#else
        snprintf(err, cap, "NET_WS_TLS_UNAVAILABLE: wss:// needs a TLS transport");
        return 0;
#endif
    }
    if (conn->connected) ws_send_frame(conn->fd, 0x8, (const unsigned char *)"", 0, err, cap);
    if (conn->fd != PKG_INVALID_SOCKET) pk_socket_close(conn->fd);
    conn->fd = PKG_INVALID_SOCKET;
    conn->connected = 0;
    return 1;
}

int mellowrt_ws_state(int handle, int *connected, char *url, size_t url_cap,
                      char *last_error, size_t err_cap) {
    WsConn *conn = ws_lookup(handle);
    if (!conn) return 0;
    if (connected) *connected = conn->connected;
    if (url && url_cap) snprintf(url, url_cap, "%s", conn->url);
    if (last_error && err_cap) snprintf(last_error, err_cap, "%s", conn->last_error);
    return 1;
}

void mellowrt_ws_release_all(void) {
    char err[128];
    int i;
    for (i = 0; i < 16; ++i) {
        if (ws_conns[i].used) {
            if (ws_conns[i].transport == 1) {
#ifdef _WIN32
                if (ws_conns[i].connected && pk_winhttp.ws_close)
                    pk_winhttp.ws_close(ws_conns[i].ws, 1000, NULL, 0);
                if (ws_conns[i].ws) pk_winhttp.close(ws_conns[i].ws);
                if (ws_conns[i].connection) pk_winhttp.close(ws_conns[i].connection);
                if (ws_conns[i].session) pk_winhttp.close(ws_conns[i].session);
#endif
            } else {
                if (ws_conns[i].connected)
                    ws_send_frame(ws_conns[i].fd, 0x8, (const unsigned char *)"", 0,
                                  err, sizeof err);
                if (ws_conns[i].fd != PKG_INVALID_SOCKET) pk_socket_close(ws_conns[i].fd);
            }
            ws_conns[i].used = 0;
            ws_conns[i].connected = 0;
        }
    }
}
