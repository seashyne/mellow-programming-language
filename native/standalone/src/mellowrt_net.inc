/* Native net host bindings: HTTP GET/POST through the shared package
 * transport. WebSocket remains a Python-VM service for now and fails with an
 * explicit error instead of a missing-syscall message. */

#include <ctype.h>

#define NET_DEFAULT_MAX_BYTES 262144LL
#define NET_DEFAULT_TIMEOUT_S 10.0

static void net_env_defaults(MellowRuntimeContext *ctx) {
    const char *env;
    if (!ctx->allow_net) {
        env = getenv("MELLOW_ALLOW_NET");
        if (env && *env && strcmp(env, "0") != 0) ctx->allow_net = 1;
    }
    if (!ctx->net_http_allow[0]) {
        env = getenv("MELLOW_NET_HTTP_ALLOW");
        if (env && *env)
            snprintf(ctx->net_http_allow, sizeof ctx->net_http_allow, "%s", env);
    }
    if (!ctx->net_ws_allow[0]) {
        env = getenv("MELLOW_NET_WS_ALLOW");
        if (env && *env)
            snprintf(ctx->net_ws_allow, sizeof ctx->net_ws_allow, "%s", env);
    }
    if (ctx->net_max_bytes <= 0) {
        env = getenv("MELLOW_NET_MAX_BYTES");
        ctx->net_max_bytes = env && *env ? strtoll(env, NULL, 10) : NET_DEFAULT_MAX_BYTES;
        if (ctx->net_max_bytes <= 0) ctx->net_max_bytes = NET_DEFAULT_MAX_BYTES;
    }
    if (ctx->net_timeout_s <= 0) {
        env = getenv("MELLOW_NET_TIMEOUT");
        ctx->net_timeout_s = env && *env ? atof(env) : NET_DEFAULT_TIMEOUT_S;
        if (ctx->net_timeout_s < 1.0) ctx->net_timeout_s = 1.0;
        if (ctx->net_timeout_s > 120.0) ctx->net_timeout_s = 120.0;
    }
}

/* Origin/path-boundary allowlist: comma-separated prefixes, whitespace trimmed.
   A prefix without a trailing '/', '?', or '#' must end at a URL boundary so
   "https://api.example.com" cannot match "https://api.example.com.evil.com"
   or "https://api.example.com@evil.com". */
static int net_prefix_matches(const char *prefix, size_t len, const char *url) {
    char last;
    if (!len || strncmp(url, prefix, len) != 0) return 0;
    last = prefix[len - 1];
    if (last == '/' || last == '?' || last == '#') return 1;
    {
        char next = url[len];
        return next == '\0' || next == '/' || next == '?' || next == '#';
    }
}

static int net_url_allowed(const char *allow, const char *url) {
    const char *cursor = allow;
    if (!allow || !*allow || !url || !*url) return 0;
    while (*cursor) {
        const char *comma = strchr(cursor, ',');
        const char *start = cursor;
        size_t len = comma ? (size_t)(comma - cursor) : strlen(cursor);
        while (len && isspace((unsigned char)*start)) { start++; len--; }
        while (len && isspace((unsigned char)start[len - 1])) len--;
        if (net_prefix_matches(start, len, url)) return 1;
        if (!comma) break;
        cursor = comma + 1;
    }
    return 0;
}

static int net_check_http(MellowRuntimeContext *ctx, const char *url) {
    if (!ctx->allow_net) return std_error(ctx, "SANDBOX: net is disabled");
    if (!ctx->net_http_allow[0])
        return std_error(ctx, "SANDBOX: net_http: no allowlist configured");
    if (!net_url_allowed(ctx->net_http_allow, url))
        return std_error(ctx, "SANDBOX: net_http: url not allowlisted");
    return 1;
}

/* json.encode keeps Python's default spaces; the reference net calls use the
   compact separators, so strip whitespace outside string literals. */
static char *net_compact_json(const char *text, size_t len, size_t *out_len) {
    char *out = (char *)malloc(len + 1);
    size_t i, w = 0;
    int in_string = 0, escaped = 0;
    if (!out) return NULL;
    for (i = 0; i < len; ++i) {
        char c = text[i];
        if (in_string) {
            out[w++] = c;
            if (escaped) escaped = 0;
            else if (c == '\\') escaped = 1;
            else if (c == '"') in_string = 0;
            continue;
        }
        if (c == '"') { in_string = 1; out[w++] = c; continue; }
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
        out[w++] = c;
    }
    out[w] = '\0';
    *out_len = w;
    return out;
}

static int net_http_call(MellowRuntimeContext *ctx, int32_t id, const MValue *args,
                         size_t argc, MValue *out) {    const char *method = id == 400 ? "GET" : "POST";
    const char *required = id == 400 ? "net_http_get expects 1 arg: url"
                                     : "net_http_post expects 2 args: url, json_obj";
    char *url = NULL, *token = NULL, *body = NULL, *compact_body = NULL;
    size_t url_len = 0, token_len = 0, body_len = 0, compact_len = 0;
    MValue payload = mval_none();
    int status = 0, ok = 0;
    char err[512] = {0};
    char message[256];

    if (argc < (size_t)(id == 400 ? 1 : 2)) return std_error(ctx, required);
    url = ai_value_text(&args[0], &url_len);
    if (!url || !url_len) {
        free(url);
        return std_error(ctx, required);
    }
    net_env_defaults(ctx);
    if (!net_check_http(ctx, url)) goto done;
    if (argc > (size_t)(id == 400 ? 1 : 2) && args[id == 400 ? 1 : 2].tag != MVAL_NONE) {
        token = ai_value_text(&args[id == 400 ? 1 : 2], &token_len);
        if (!token) token_len = 0;
    }
    if (id == 401) {
        if (args[1].tag != MVAL_MAP) {
            std_error(ctx, "net_http_post: json_obj must be a map");
            goto done;
        }
        if (!std_json_syscall(ctx, 266, &args[1], 1, &payload)) {
            std_error(ctx, "net_http_post: json_obj must be a map");
            goto done;
        }
        compact_body = net_compact_json(payload.as.str.ptr, payload.as.str.len, &compact_len);
        if (!compact_body) {
            std_error(ctx, "net_http_post: out of memory");
            goto done;
        }
    }
    if (!mellowrt_http_fetch(method, url, token, id == 401 ? compact_body : NULL,
                             (int)(ctx->net_timeout_s + 0.5), &body, &body_len,
                             &status, err, sizeof err)) {
        std_error(ctx, err[0] ? err : "NET_HTTP_FAILED: request failed");
        goto done;
    }
    if (status >= 400) {
        snprintf(message, sizeof message, "NET_HTTP_STATUS: %d", status);
        std_error(ctx, message);
        goto done;
    }
    if ((long long)body_len > ctx->net_max_bytes) {
        std_error(ctx, "NET_QUOTA_BYTES: response too large");
        goto done;
    }
    {
        MValue raw = mval_str(body, body_len);
        MValue parsed = mval_none();
        if (!std_json_decode_syscall(ctx, &raw, 1, &parsed)) {
            std_error(ctx, "NET_HTTP_BAD_JSON: server response is not valid json");
            goto done;
        }
        if (parsed.tag != MVAL_MAP) {
            mvalue_free(&parsed);
            std_error(ctx, "NET_HTTP_BAD_JSON: server response must be a json object");
            goto done;
        }
        *out = parsed;
        ok = 1;
    }
done:
    free(url);
    free(token);
    free(body);
    free(compact_body);
    mvalue_free(&payload);
    return ok;
}

static int net_utf8_valid(const unsigned char *text, size_t len) {
    size_t i = 0;
    while (i < len) {
        unsigned char c = text[i++];
        unsigned int cp;
        int extra, k;
        if (c < 0x80u) continue;
        if ((c & 0xe0u) == 0xc0u) { extra = 1; cp = c & 0x1fu; }
        else if ((c & 0xf0u) == 0xe0u) { extra = 2; cp = c & 0x0fu; }
        else if ((c & 0xf8u) == 0xf0u) { extra = 3; cp = c & 0x07u; }
        else return 0;
        if (i + (size_t)extra > len) return 0;
        for (k = 0; k < extra; ++k) {
            unsigned char cc = text[i++];
            if ((cc & 0xc0u) != 0x80u) return 0;
            cp = (cp << 6) | (cc & 0x3fu);
        }
        if ((extra == 1 && cp < 0x80u) || (extra == 2 && cp < 0x800u) ||
            (extra == 3 && cp < 0x10000u) || cp > 0x10ffffu ||
            (cp >= 0xd800u && cp <= 0xdfffu))
            return 0;
    }
    return 1;
}

static void net_base64(const unsigned char *data, size_t len, char *out, size_t cap) {
    static const char table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t i, w = 0;
    for (i = 0; i + 2 < len; i += 3) {
        unsigned int v = ((unsigned int)data[i] << 16) | ((unsigned int)data[i + 1] << 8) | data[i + 2];
        if (w + 5 > cap) break;
        out[w++] = table[(v >> 18) & 63];
        out[w++] = table[(v >> 12) & 63];
        out[w++] = table[(v >> 6) & 63];
        out[w++] = table[v & 63];
    }
    if (i < len && w + 5 <= cap) {
        unsigned int v = (unsigned int)data[i] << 16;
        if (i + 1 < len) v |= (unsigned int)data[i + 1] << 8;
        out[w++] = table[(v >> 18) & 63];
        out[w++] = table[(v >> 12) & 63];
        out[w++] = i + 1 < len ? table[(v >> 6) & 63] : '=';
        out[w++] = '=';
    }
    out[w] = '\0';
}

static int net_ws_allowed(MellowRuntimeContext *ctx, const char *url) {
    if (!ctx->allow_net) return std_error(ctx, "SANDBOX: net is disabled");
    if (!ctx->net_ws_allow[0])
        return std_error(ctx, "SANDBOX: net_ws: no allowlist configured");
    if (!net_url_allowed(ctx->net_ws_allow, url))
        return std_error(ctx, "SANDBOX: net_ws: url not allowlisted");
    return 1;
}

static int net_ws_connect_call(MellowRuntimeContext *ctx, const MValue *args,
                               size_t argc, MValue *out) {
    char *url = NULL, *token = NULL;
    size_t url_len = 0, token_len = 0;
    char err[512] = {0};
    int handle;
    if (argc < 1) return std_error(ctx, "net_ws_connect expects 1 arg: url");
    url = ai_value_text(&args[0], &url_len);
    if (!url || !url_len) {
        free(url);
        return std_error(ctx, "net_ws_connect expects 1 arg: url");
    }
    net_env_defaults(ctx);
    if (!net_ws_allowed(ctx, url)) { free(url); return 0; }
    if (argc > 1 && args[1].tag != MVAL_NONE) token = ai_value_text(&args[1], &token_len);
    handle = mellowrt_ws_connect(url, token, (int)(ctx->net_timeout_s + 0.5), err, sizeof err);
    free(url);
    free(token);
    if (handle <= 0)
        return std_error(ctx, err[0] ? err : "NET_WS_CONNECT: websocket connection failed");
    *out = mval_i64(handle);
    return 1;
}

static int net_ws_send_call(MellowRuntimeContext *ctx, const MValue *args,
                            size_t argc, MValue *out) {
    int64_t handle;
    MValue payload = mval_none();
    const unsigned char *data = NULL;
    char *compact = NULL;
    size_t len = 0, compact_len = 0;
    char err[512] = {0};
    int ok;
    if (argc < 2 || !ai_integer(&args[0], &handle))
        return std_error(ctx, "net_ws_send expects 2 args: conn_id, data");
    net_env_defaults(ctx);
    if (args[1].tag == MVAL_STR || args[1].tag == MVAL_BYTES) {
        data = (const unsigned char *)args[1].as.str.ptr;
        len = args[1].as.str.len;
    } else {
        if (!std_json_syscall(ctx, 266, &args[1], 1, &payload))
            return std_error(ctx, "net_ws_send: data must be a string, bytes, map, or list");
        compact = net_compact_json(payload.as.str.ptr, payload.as.str.len, &compact_len);
        if (!compact) {
            mvalue_free(&payload);
            return std_error(ctx, "net_ws_send: out of memory");
        }
        data = (const unsigned char *)compact;
        len = compact_len;
    }
    if ((long long)len > ctx->net_max_bytes) {
        free(compact);
        mvalue_free(&payload);
        return std_error(ctx, "NET_QUOTA_BYTES: payload too large");
    }
    ok = mellowrt_ws_send((int)handle, data, len, err, sizeof err);
    free(compact);
    mvalue_free(&payload);
    *out = mval_bool(ok);
    return 1;
}

static int net_ws_recv_call(MellowRuntimeContext *ctx, const MValue *args,
                            size_t argc, MValue *out) {
    int64_t handle;
    double timeout = 0.0;
    unsigned char *data = NULL;
    size_t len = 0;
    int closed = 0;
    char err[512] = {0};
    if (argc < 1 || !ai_integer(&args[0], &handle))
        return std_error(ctx, "net_ws_recv expects 1 arg: conn_id");
    if (argc > 1 && !ai_number(&args[1], &timeout)) timeout = 0.0;
    net_env_defaults(ctx);
    if (!mellowrt_ws_recv((int)handle, timeout, &data, &len, &closed, err, sizeof err)) {
        *out = mval_none();
        return 1;
    }
    if (!data) {
        *out = mval_none();
        return 1;
    }
    if ((long long)len > ctx->net_max_bytes) {
        free(data);
        return std_error(ctx, "NET_QUOTA_BYTES: incoming message too large");
    }
    if (net_utf8_valid(data, len)) {
        *out = mval_owned_copy((const char *)data, len);
    } else {
        char *encoded = (char *)malloc(len * 2 + 4);
        if (!encoded) {
            free(data);
            return std_error(ctx, "NET_WS_IO: out of memory");
        }
        net_base64(data, len, encoded, len * 2 + 4);
        *out = mval_owned_copy(encoded, strlen(encoded));
        free(encoded);
    }
    free(data);
    return 1;
}

static int net_ws_close_call(MellowRuntimeContext *ctx, const MValue *args,
                             size_t argc, MValue *out) {
    int64_t handle;
    char err[256] = {0};
    if (argc < 1 || !ai_integer(&args[0], &handle))
        return std_error(ctx, "net_ws_close expects 1 arg: conn_id");
    *out = mval_bool(mellowrt_ws_close((int)handle, err, sizeof err));
    return 1;
}

static int net_ws_state_call(MellowRuntimeContext *ctx, const MValue *args,
                             size_t argc, MValue *out) {
    int64_t handle;
    int connected = 0;
    char url[1024] = {0}, last_error[256] = {0};
    if (argc < 1 || !ai_integer(&args[0], &handle))
        return std_error(ctx, "net_ws_state expects 1 arg: conn_id");
    if (!mellowrt_ws_state((int)handle, &connected, url, sizeof url,
                           last_error, sizeof last_error)) {
        if (!ai_map_new(out, 2)) return std_error(ctx, "NET_WS_IO: out of memory");
        ai_map_put(out, "ok", mval_bool(0));
        ai_map_put_str(out, "error", "unknown connection");
        return 1;
    }
    if (!ai_map_new(out, 4)) return std_error(ctx, "NET_WS_IO: out of memory");
    ai_map_put(out, "ok", mval_bool(1));
    ai_map_put_str(out, "url", url);
    ai_map_put(out, "connected", mval_bool(connected));
    ai_map_put(out, "error", last_error[0] ? mval_owned_copy(last_error, strlen(last_error)) : mval_none());
    return 1;
}

static int mellowrt_net_syscall(MellowRuntimeContext *ctx, int32_t id,
                                const MValue *args, size_t argc, MValue *out) {
    *out = mval_none();
    if (!ctx) return 0;
    if (id == 400 || id == 401) return net_http_call(ctx, id, args, argc, out);
    if (id == 402) return net_ws_connect_call(ctx, args, argc, out);
    if (id == 403) return net_ws_send_call(ctx, args, argc, out);
    if (id == 404) return net_ws_recv_call(ctx, args, argc, out);
    if (id == 405) return net_ws_close_call(ctx, args, argc, out);
    if (id == 406) return net_ws_state_call(ctx, args, argc, out);
    return std_error(ctx, "unknown net syscall");
}
