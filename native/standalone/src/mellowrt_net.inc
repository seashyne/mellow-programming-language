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

/* Prefix allowlist: comma-separated entries, whitespace trimmed. The reference
   checks url.startswith(prefix), so a prefix does not need a trailing slash. */
static int net_url_allowed(const char *allow, const char *url) {
    const char *cursor = allow;
    if (!allow || !*allow) return 0;
    while (*cursor) {
        const char *comma = strchr(cursor, ',');
        const char *start = cursor;
        size_t len = comma ? (size_t)(comma - cursor) : strlen(cursor);
        while (len && isspace((unsigned char)*start)) { start++; len--; }
        while (len && isspace((unsigned char)start[len - 1])) len--;
        if (len && strncmp(url, start, len) == 0) return 1;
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

static int net_http_call(MellowRuntimeContext *ctx, int32_t id, const MValue *args,
                         size_t argc, MValue *out) {
    const char *method = id == 400 ? "GET" : "POST";
    const char *required = id == 400 ? "net_http_get expects 1 arg: url"
                                     : "net_http_post expects 2 args: url, json_obj";
    char *url = NULL, *token = NULL, *body = NULL;
    size_t url_len = 0, token_len = 0, body_len = 0;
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
    }
    if (!mellowrt_http_fetch(method, url, token, id == 401 ? payload.as.str.ptr : NULL,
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
    mvalue_free(&payload);
    return ok;
}

static int mellowrt_net_syscall(MellowRuntimeContext *ctx, int32_t id,
                                const MValue *args, size_t argc, MValue *out) {
    *out = mval_none();
    if (!ctx) return 0;
    if (id == 400 || id == 401) return net_http_call(ctx, id, args, argc, out);
    if (id >= 402 && id <= 406)
        return std_error(ctx,
                         "NET_WS_UNAVAILABLE: websocket support is not built into the native runtime");
    return std_error(ctx, "unknown net syscall");
}
