/* JSON-RPC 2.0 Content-Length framing and minimal string-aware JSON field
 * extractors for `mellow lsp`. */

static void lsp_write_frame(const char *json, size_t len) {
    fprintf(stdout, "Content-Length: %lu\r\n\r\n", (unsigned long)len);
    if (len) fwrite(json, 1, len, stdout);
    fflush(stdout);
}

static char *lsp_read_frame(size_t *out_len) {
    char line[512];
    long content_len = -1;
    while (fgets(line, sizeof(line), stdin)) {
        if (line[0] == '\r' || line[0] == '\n') break;
        if (strncmp(line, "Content-Length:", 15) == 0) {
            content_len = strtol(line + 15, NULL, 10);
        }
    }
    if (content_len <= 0 || content_len > 16 * 1024 * 1024) return NULL;
    char *buf = (char *)malloc((size_t)content_len + 1u);
    if (!buf) return NULL;
    if (fread(buf, 1, (size_t)content_len, stdin) != (size_t)content_len) {
        free(buf);
        return NULL;
    }
    buf[content_len] = '\0';
    if (out_len) *out_len = (size_t)content_len;
    return buf;
}

static const char *lsp_skip_ws(const char *p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

/* Scan JSON skipping over quoted string values so code inside "text" cannot
 * masquerade as a top-level RPC key. */
static const char *lsp_find_key_nth(const char *json, const char *key, int last) {
    size_t klen = strlen(key);
    const char *p = json, *found = NULL;
    while (*p) {
        if (*p == '"') {
            const char *ks = p + 1;
            p++;
            while (*p && *p != '"') {
                if (*p == '\\' && p[1]) p += 2;
                else p++;
            }
            size_t len = (size_t)(p - ks);
            if (*p == '"') p++;
            if (len == klen && memcmp(ks, key, klen) == 0) {
                const char *after = lsp_skip_ws(p);
                if (*after == ':') {
                    const char *val = lsp_skip_ws(after + 1);
                    if (!last) return val;
                    found = val;
                }
            }
            continue;
        }
        p++;
    }
    return found;
}

static const char *lsp_find_key(const char *json, const char *key) {
    return lsp_find_key_nth(json, key, 0);
}

static char *lsp_decode_json_str(const char *p) {
    if (!p || *p != '"') return NULL;
    p++;
    FmtBuf b = {0};
    while (*p && *p != '"') {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') fb_putc(&b, '\n');
            else if (*p == 'r') fb_putc(&b, '\r');
            else if (*p == 't') fb_putc(&b, '\t');
            else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                char hx[5] = {p[1], p[2], p[3], p[4], '\0'};
                unsigned int cp = (unsigned int)strtoul(hx, NULL, 16);
                char enc[4];
                size_t n = utf8_encode(cp, enc);
                fb_putn(&b, enc, n);
                p += 4;
            } else {
                fb_putc(&b, *p);
            }
            p++;
            continue;
        }
        fb_putc(&b, *p++);
    }
    return b.data ? b.data : copy_text("", 0);
}

static char *lsp_get_str(const char *json, const char *key) {
    const char *v = lsp_find_key(json, key);
    return v ? lsp_decode_json_str(v) : NULL;
}

static char *lsp_get_last_str(const char *json, const char *key) {
    const char *v = lsp_find_key_nth(json, key, 1);
    return v ? lsp_decode_json_str(v) : NULL;
}

static int lsp_get_id(const char *json, char *out, size_t cap) {
    const char *v = lsp_find_key(json, "id");
    if (!v) return 0;
    size_t w = 0;
    if (*v == '"') {
        out[w++] = *v++;
        while (*v && *v != '"' && w + 2 < cap) out[w++] = *v++;
        if (*v == '"') out[w++] = *v;
    } else {
        while (*v && (isdigit((unsigned char)*v) || *v == '-') && w + 1 < cap) out[w++] = *v++;
    }
    out[w] = '\0';
    return w > 0;
}
