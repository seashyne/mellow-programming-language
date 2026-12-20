/* HTTP(S) transport and JSON tag parser for mellow update. */

static int upd_url_is_safe(const char *url) {
    if (!url || (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0)) return 0;
    for (const char *p = url; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c < 0x21 || c == '"' || c == '\'' || c == '`' || c == '$' || c == ';' ||
            c == '|' || c == '&' || c == '<' || c == '>' || c == '\\' || c == '\n' || c == '\r') {
            return 0;
        }
    }
    return 1;
}

static int upd_write_all(const char *path, const char *data, size_t len) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int ok = (len == 0 || fwrite(data, 1, len, f) == len);
    fclose(f);
    return ok;
}

static char *upd_read_all(const char *path, size_t *out_len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return NULL; }
    rewind(f);
    char *buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return NULL; }
    size_t got = sz > 0 ? fread(buf, 1, (size_t)sz, f) : 0;
    fclose(f);
    if (got != (size_t)sz) { free(buf); return NULL; }
    buf[sz] = '\0';
    if (out_len) *out_len = (size_t)sz;
    return buf;
}

/* Fetch URL into an owned NUL-terminated buffer. Uses mellowrt_http_fetch first
 * (handles http:// natively and https:// via WinHTTP/libcurl when linked),
 * falling back to system curl on Unix when libcurl is not linked. */
static int upd_http_get(const char *url, char **out_body, size_t *out_len, char *err, size_t err_cap) {
    if (!upd_url_is_safe(url)) {
        snprintf(err, err_cap, "invalid or unsafe URL: %s", url ? url : "(null)");
        return 0;
    }
    int status = 0;
    char fetch_err[256] = {0};
    if (mellowrt_http_fetch("GET", url, NULL, NULL, 30, out_body, out_len, &status,
                            fetch_err, sizeof(fetch_err))) {
        if (status >= 200 && status < 300) return 1;
        free(*out_body);
        *out_body = NULL;
        snprintf(err, err_cap, "HTTP %d fetching %s", status, url);
        return 0;
    }
#ifndef _WIN32
    /* Fallback for https:// on POSIX builds compiled without libcurl */
    if (strncmp(url, "https://", 8) == 0) {
        char tmp[256], code_tmp[256];
        snprintf(tmp, sizeof(tmp), "/tmp/mellow_upd_fetch_%ld.tmp", (long)getpid());
        snprintf(code_tmp, sizeof(code_tmp), "/tmp/mellow_upd_code_%ld.tmp", (long)getpid());
        char cmd[2048];
        snprintf(cmd, sizeof(cmd),
                 "curl -sSL -A \"mellow-updater/%s\" --max-time 30 -o \"%s\" -w \"%%{http_code}\" \"%s\" >\"%s\" 2>/dev/null",
                 MELLOW_VERSION_STR, tmp, url, code_tmp);
        int rc = system(cmd);
        int http_code = 0;
        char *cbuf = upd_read_all(code_tmp, NULL);
        if (cbuf) { http_code = atoi(cbuf); free(cbuf); }
        remove(code_tmp);
        if (rc == 0 && http_code >= 200 && http_code < 300) {
            *out_body = upd_read_all(tmp, out_len);
            remove(tmp);
            if (*out_body) return 1;
        }
        remove(tmp);
        if (http_code > 0) {
            snprintf(err, err_cap, "HTTP %d fetching %s", http_code, url);
            return 0;
        }
    }
#endif
    snprintf(err, err_cap, "%s", fetch_err[0] ? fetch_err : "network fetch failed");
    return 0;
}

static int upd_download_file(const char *url, const char *dest_path, char *err, size_t err_cap) {
    if (!upd_url_is_safe(url)) {
        snprintf(err, err_cap, "invalid download URL");
        return 0;
    }
    char *body = NULL;
    size_t body_len = 0;
    if (upd_http_get(url, &body, &body_len, err, err_cap)) {
        int ok = upd_write_all(dest_path, body, body_len);
        free(body);
        if (!ok) snprintf(err, err_cap, "cannot write %s", dest_path);
        return ok;
    }
    return 0;
}

/* Extract JSON string value for a given key (e.g. "tag_name" or "version"). */
static int upd_json_string(const char *json, const char *key, char *out, size_t cap) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != ':') return 0;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != '"') return 0;
    p++;
    size_t n = 0;
    while (*p && *p != '"' && n + 1 < cap) {
        if (*p == '\\' && p[1]) p++;
        out[n++] = *p++;
    }
    out[n] = '\0';
    return n > 0;
}
