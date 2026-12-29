/* Structured JSON diagnostics (`mellow check --json`) and reusable diagnostic
 * collection for `mellow lsp`. */

typedef struct {
    int line;
    int col;
    char severity[16];
    char source[16];
    char message[256];
} MDiag;

struct MDiagList {
    MDiag items[64];
    int count;
    int total;
};

static void json_escape_append(FmtBuf *b, const char *s) {
    if (!s) return;
    for (const char *p = s; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c == '"') fb_putn(b, "\\\"", 2);
        else if (c == '\\') fb_putn(b, "\\\\", 2);
        else if (c == '\n') fb_putn(b, "\\n", 2);
        else if (c == '\r') fb_putn(b, "\\r", 2);
        else if (c == '\t') fb_putn(b, "\\t", 2);
        else if (c < 0x20) {
            char esc[8];
            snprintf(esc, sizeof(esc), "\\u%04x", (unsigned int)c);
            fb_putn(b, esc, strlen(esc));
        } else {
            fb_putc(b, (char)c);
        }
    }
}

static void diag_push(MDiagList *list, int line, int col,
                      const char *severity, const char *source, const char *msg) {
    if (!list) return;
    list->total++;
    if (list->count >= 64) return;
    MDiag *d = &list->items[list->count++];
    d->line = line < 1 ? 1 : line;
    d->col = col < 1 ? 1 : col;
    snprintf(d->severity, sizeof(d->severity), "%s", severity ? severity : "error");
    snprintf(d->source, sizeof(d->source), "%s", source ? source : "compile");
    snprintf(d->message, sizeof(d->message), "%s", msg ? msg : "error");
}

static void canon_report_diag(const char *path, int line, const char *msg, int *issues) {
    int col = g_canon_cur_col > 0 ? g_canon_cur_col : 1;
    if (g_canon_collector) {
        diag_push(g_canon_collector, line, col, "warning", "canonical", msg);
    } else if (*issues < 50) {
        fprintf(stderr, "%s:%d:%d: canonical error: %s\n", path, line, col, msg);
    }
    (*issues)++;
}

static void diag_parse_compile_error(const char *err, MDiagList *list) {
    int line = 1, col = 1;
    const char *msg = err ? err : "compile error";
    const char *nl = strchr(msg, '\n');
    char first[384];
    if (nl) {
        size_t n = (size_t)(nl - msg);
        if (n >= sizeof(first)) n = sizeof(first) - 1;
        memcpy(first, msg, n);
        first[n] = '\0';
    } else {
        snprintf(first, sizeof(first), "%s", msg);
    }
    const char *syn = strstr(first, ": syntax error: ");
    if (syn) {
        const char *p = syn;
        while (p > first && p[-1] != ':') p--;
        if (p > first && p[-1] == ':') {
            col = atoi(p);
            const char *q = p - 1;
            while (q > first && q[-1] != ':') q--;
            line = atoi(q);
        }
        msg = syn + 16;
    } else {
        msg = first;
    }
    diag_push(list, line, col, "error", "compile", msg);
}

static int canon_collect_source(const char *source, const char *path, MDiagList *list) {
    if (!source) return -1;
    char *decoded = NULL;
    int *ai_map = NULL, *ai_cmap = NULL;
    size_t ai_map_len = 0;
    if (mellow_is_ai_source(source, path)) {
        size_t dlen = 0;
        if (!mellow_decode_ai_source_mapped_ex(source, &decoded, &dlen, &ai_map, &ai_cmap, &ai_map_len) || !decoded) {
            free(ai_map);
            free(ai_cmap);
            return -1;
        }
        source = decoded;
    }
    int issues = 0, line_num = 1;
    const char *p = source, *start = source;
    MDiagList *saved = g_canon_collector;
    g_canon_collector = list;
    for (;;) {
        if (*p == '\n' || *p == '\0') {
            size_t len = (size_t)(p - start);
            if (len > 0 && start[len - 1] == '\r') len--;
            char line[1024];
            if (len >= sizeof(line)) len = sizeof(line) - 1;
            memcpy(line, start, len);
            line[len] = '\0';
            int has_m = (ai_map && line_num >= 1 && (size_t)line_num <= ai_map_len);
            int rep_line = has_m ? ai_map[line_num - 1] : line_num;
            g_canon_cur_col = (has_m && ai_cmap) ? ai_cmap[line_num - 1] : 1;
            canon_check_line(path ? path : "<memory>", rep_line, line, &issues);
            g_canon_cur_col = 1;
            if (*p == '\0') break;
            start = ++p;
            line_num++;
            continue;
        }
        p++;
    }
    g_canon_collector = saved;
    free(ai_map);
    free(ai_cmap);
    free(decoded);
    return issues;
}

static void check_emit_json(const char *path, int ok, size_t insn_count,
                            int strict, const MDiagList *list) {
    FmtBuf b = {0};
    fb_putn(&b, "{\"ok\":", 6);
    fb_putn(&b, ok ? "true" : "false", ok ? 4 : 5);
    fb_putn(&b, ",\"file\":\"", 9);
    json_escape_append(&b, path ? path : "<memory>");
    char tail[96];
    snprintf(tail, sizeof(tail), "\",\"instructions\":%lu,\"mode\":\"%s\",\"diagnostics\":[",
             (unsigned long)insn_count, strict ? "strict" : "check");
    fb_putn(&b, tail, strlen(tail));
    for (int i = 0; i < list->count; ++i) {
        const MDiag *d = &list->items[i];
        if (i) fb_putc(&b, ',');
        char meta[96];
        snprintf(meta, sizeof(meta), "{\"line\":%d,\"col\":%d,\"severity\":\"%s\",\"source\":\"%s\",\"message\":\"",
                 d->line, d->col, d->severity, d->source);
        fb_putn(&b, meta, strlen(meta));
        json_escape_append(&b, d->message);
        fb_putn(&b, "\"}", 2);
    }
    fb_putn(&b, "]}\n", 3);
    if (b.data) fwrite(b.data, 1, b.len, stdout);
    free(b.data);
}

int mellow_check_json_file(const char *path, int strict) {
    MDiagList list;
    memset(&list, 0, sizeof(list));
    MNativeProgram native;
    char error[512] = {0};
    memset(&native, 0, sizeof(native));
    if (!mellow_compile_file(path, &native, error, sizeof(error))) {
        diag_parse_compile_error(error[0] ? error : "compile error", &list);
        check_emit_json(path, 0, 0, strict, &list);
        return 1;
    }
    size_t insn_count = native.code_len;
    mellow_native_program_free(&native);
    if (strict) {
        char *src = read_text_file(path);
        int issues = src ? canon_collect_source(src, path, &list) : -1;
        free(src);
        if (issues != 0) {
            check_emit_json(path, 0, insn_count, strict, &list);
            return 1;
        }
    }
    check_emit_json(path, 1, insn_count, strict, &list);
    return 0;
}
