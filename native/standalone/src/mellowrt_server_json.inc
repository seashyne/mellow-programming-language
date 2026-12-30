/* Request/response serialization and VM execution helpers for mellowrt_server.c. */

#define SERVER_MAX_REQUEST_BYTES 1048576u
#define SERVER_RECV_TIMEOUT_SEC 5

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} SBuf;

static const char *arg_value(int argc, char **argv, const char *name) {
    for (int i = 0; i < argc - 1; ++i) if (!strcmp(argv[i], name)) return argv[i + 1];
    return NULL;
}

static MValue owned_str(const char *src, size_t len) {
    MValue v = mval_none();
    char *buf = (char *)calloc(len + 1, 1);
    if (!buf) return v;
    if (src && len) memcpy(buf, src, len);
    buf[len] = '\0';
    v.tag = MVAL_STR;
    v.flags = 1u;
    v.as.str.ptr = buf;
    v.as.str.len = len;
    return v;
}

static int sbuf_add(SBuf *b, const char *s, size_t n) {
    if (!b || !s) return 0;
    if (b->len + n + 1 > b->cap) {
        size_t next = b->cap ? b->cap * 2u : 256u;
        while (b->len + n + 1 > next) next *= 2u;
        char *grown = (char *)realloc(b->data, next);
        if (!grown) return 0;
        b->data = grown;
        b->cap = next;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 1;
}

static int sbuf_puts(SBuf *b, const char *s) { return sbuf_add(b, s, strlen(s)); }

static int json_escape(SBuf *b, const char *s, size_t n) {
    if (!sbuf_puts(b, "\"")) return 0;
    for (size_t i = 0; i < n; ++i) {
        unsigned char c = (unsigned char)s[i];
        char tmp[8];
        if (c == '"' || c == '\\') { tmp[0] = '\\'; tmp[1] = (char)c; if (!sbuf_add(b, tmp, 2)) return 0; }
        else if (c == '\n') { if (!sbuf_puts(b, "\\n")) return 0; }
        else if (c == '\r') { if (!sbuf_puts(b, "\\r")) return 0; }
        else if (c == '\t') { if (!sbuf_puts(b, "\\t")) return 0; }
        else if (c < 32) { snprintf(tmp, sizeof(tmp), "\\u%04x", (unsigned)c); if (!sbuf_puts(b, tmp)) return 0; }
        else if (!sbuf_add(b, (const char *)&c, 1)) return 0;
    }
    return sbuf_puts(b, "\"");
}

static int value_json(SBuf *b, const MValue *v) {
    char tmp[64];
    if (!v) return sbuf_puts(b, "null");
    switch (v->tag) {
    case MVAL_NONE: return sbuf_puts(b, "null");
    case MVAL_BOOL: return sbuf_puts(b, v->as.boolean ? "true" : "false");
    case MVAL_I64: snprintf(tmp, sizeof(tmp), "%lld", (long long)v->as.i64); return sbuf_puts(b, tmp);
    case MVAL_F64: snprintf(tmp, sizeof(tmp), "%g", v->as.f64); return sbuf_puts(b, tmp);
    case MVAL_STR: return json_escape(b, v->as.str.ptr ? v->as.str.ptr : "", v->as.str.len);
    case MVAL_LIST:
        if (!sbuf_puts(b, "[")) return 0;
        for (size_t i = 0; i < v->as.list.len; ++i) {
            if (i && !sbuf_puts(b, ",")) return 0;
            if (!value_json(b, &v->as.list.items[i])) return 0;
        }
        return sbuf_puts(b, "]");
    case MVAL_MAP:
        if (!sbuf_puts(b, "{")) return 0;
        for (size_t i = 0; i < v->as.map.len; ++i) {
            if (i && !sbuf_puts(b, ",")) return 0;
            if (v->as.map.keys[i].tag == MVAL_STR) {
                if (!json_escape(b, v->as.map.keys[i].as.str.ptr ? v->as.map.keys[i].as.str.ptr : "", v->as.map.keys[i].as.str.len)) return 0;
            } else if (!json_escape(b, "key", 3)) return 0;
            if (!sbuf_puts(b, ":") || !value_json(b, &v->as.map.values[i])) return 0;
        }
        return sbuf_puts(b, "}");
    default:
        return json_escape(b, mvalue_tag_name(v->tag), strlen(mvalue_tag_name(v->tag)));
    }
}

static int value_text(SBuf *b, const MValue *v) {
    char tmp[64];
    if (!v || v->tag == MVAL_NONE) return 1;
    if (v->tag == MVAL_STR) return sbuf_add(b, v->as.str.ptr ? v->as.str.ptr : "", v->as.str.len);
    if (v->tag == MVAL_BOOL) return sbuf_puts(b, v->as.boolean ? "true" : "false");
    if (v->tag == MVAL_I64) { snprintf(tmp, sizeof(tmp), "%lld", (long long)v->as.i64); return sbuf_puts(b, tmp); }
    if (v->tag == MVAL_F64) { snprintf(tmp, sizeof(tmp), "%g", v->as.f64); return sbuf_puts(b, tmp); }
    return value_json(b, v);
}

static MValue make_request(const char *method, const char *path, const char *query, const char *body) {
    MValue req = mval_none();
    req.tag = MVAL_MAP;
    req.as.map.len = req.as.map.cap = 4;
    req.as.map.keys = (MValue *)calloc(4, sizeof(MValue));
    req.as.map.values = (MValue *)calloc(4, sizeof(MValue));
    if (!req.as.map.keys || !req.as.map.values) { free(req.as.map.keys); free(req.as.map.values); return mval_none(); }
    req.as.map.keys[0] = owned_str("method", 6); req.as.map.values[0] = owned_str(method, strlen(method));
    req.as.map.keys[1] = owned_str("path", 4); req.as.map.values[1] = owned_str(path, strlen(path));
    req.as.map.keys[2] = owned_str("query", 5); req.as.map.values[2] = owned_str(query, strlen(query));
    req.as.map.keys[3] = owned_str("body", 4); req.as.map.values[3] = owned_str(body, strlen(body));
    return req;
}

static int run_app(const MNativeProgram *native, const MValue *req, SBuf *body, int *status, const char **content_type) {
    MProgram prog;
    MVM vm;
    MRunResult rr;
    MellowRuntimeContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.server_request = *req;
    ctx.server_response_body = mval_none();
    ctx.server_response_status = 204;
    snprintf(ctx.server_response_content_type, sizeof(ctx.server_response_content_type), "%s", "text/plain; charset=utf-8");
    prog = (MProgram){native->code, native->code_len, native->consts, native->const_len, native->spans, native->span_len, native->source_name};
    mvm_init(&vm);
    ctx.vm = &vm;
    vm.syscall.fn = mellowrt_default_syscall;
    vm.syscall.user = &ctx;
    memset(&rr, 0, sizeof(rr));
    int ok = mvm_run(&vm, &prog, &rr);
    if (!ok || rr.failed) {
        *status = 500;
        *content_type = "text/plain; charset=utf-8";
        sbuf_puts(body, rr.error_message ? rr.error_message : "runtime error");
    } else if (ctx.server_response_set) {
        *status = ctx.server_response_status;
        *content_type = ctx.server_response_content_type;
        if (strstr(ctx.server_response_content_type, "json")) value_json(body, &ctx.server_response_body);
        else value_text(body, &ctx.server_response_body);
    } else {
        *status = 204;
        *content_type = "text/plain; charset=utf-8";
    }
    mvalue_free(&ctx.server_response_body);
    mvalue_free(&rr.result);
    mellowrt_data_release(&ctx);
    mellowrt_save_context_release(&ctx);
    ctx.vm = NULL;
    mvm_free(&vm);
    return 1;
}

static const char *reason_phrase(int status) {
    switch (status) {
    case 200: return "OK";
    case 201: return "Created";
    case 202: return "Accepted";
    case 204: return "No Content";
    case 301: return "Moved Permanently";
    case 302: return "Found";
    case 304: return "Not Modified";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 413: return "Payload Too Large";
    case 429: return "Too Many Requests";
    case 500: return "Internal Server Error";
    case 502: return "Bad Gateway";
    case 503: return "Service Unavailable";
    default:  return (status >= 200 && status < 300) ? "OK" : "Error";
    }
}
