/* Shared dynamic helpers for AI Compact Mode (`@mai1` / `.mai`):
 *   - `MIntBuf` dynamic line-number source map (`decoded_line -> ai_line`)
 *   - Dynamic `FmtBuf` type compaction / expansion (no 1024-byte cap)
 *   - Dynamic line splitter and safe continuation check after `}` */

typedef struct {
    int *data;
    size_t len;
    size_t cap;
} MIntBuf;

static int ib_push(MIntBuf *b, int val) {
    if (b->len >= b->cap) {
        size_t next = b->cap ? b->cap * 2 : 128;
        int *p = (int *)realloc(b->data, sizeof(int) * next);
        if (!p) return 0;
        b->data = p;
        b->cap = next;
    }
    b->data[b->len++] = val;
    return 1;
}

static void ai_trim_slice(const char *s, size_t n, const char **out_s, size_t *out_n) {
    while (n > 0 && isspace((unsigned char)*s)) { s++; n--; }
    while (n > 0 && isspace((unsigned char)s[n - 1])) n--;
    *out_s = s;
    *out_n = n;
}

static int ai_has_long_line(const char *src, size_t limit) {
    size_t cur = 0;
    for (const char *p = src; *p; ++p) {
        if (*p == '\n') cur = 0;
        else if (++cur >= limit) return 1;
    }
    return 0;
}

/* Dynamic equivalent of fmt_split_line (never truncates long code/comments). */
static int ai_split_line_dyn(const char *raw, size_t len, FmtBuf *code, FmtBuf *cmt) {
    size_t i = 0;
    while (i < len && (raw[i] == ' ' || raw[i] == '\t')) i++;
    char quote = 0;
    int depth = 0, cmt_skip = 0;
    size_t code_end = len, cmt_start = len;
    for (size_t k = i; k < len; ++k) {
        char ch = raw[k];
        if (quote) {
            if (ch == '\\' && k + 1 < len) { k++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '(' || ch == '[' || ch == '{') { depth++; continue; }
        if ((ch == ')' || ch == ']' || ch == '}') && depth > 0) { depth--; continue; }
        if (depth == 0 && ch == '#') { cmt_start = k; cmt_skip = 1; code_end = k; break; }
        if (depth == 0 && ch == '-' && k + 1 < len && raw[k + 1] == '-') {
            cmt_start = k; cmt_skip = 2; code_end = k; break;
        }
        if (depth == 0 && ch == '/' && k + 1 < len && raw[k + 1] == '/') {
            cmt_start = k; cmt_skip = 2; code_end = k; break;
        }
    }
    size_t ce = code_end;
    while (ce > i && isspace((unsigned char)raw[ce - 1])) ce--;
    if (ce > i && !fb_putn(code, raw + i, ce - i)) return 0;
    if (!code->data && !fb_putn(code, "", 0)) return 0;

    if (cmt_start < len) {
        size_t rs = cmt_start + (size_t)cmt_skip, re = len;
        while (re > rs && isspace((unsigned char)raw[re - 1])) re--;
        if (!fb_putc(cmt, '#')) return 0;
        if (cmt_skip == 2 && rs < re && raw[rs] != ' ' && raw[rs] != '\t') {
            if (!fb_putc(cmt, ' ')) return 0;
        }
        if (re > rs && !fb_putn(cmt, raw + rs, re - rs)) return 0;
    }
    if (!cmt->data && !fb_putn(cmt, "", 0)) return 0;
    return 1;
}

static void ai_type_lookup(const char *in, size_t n, int compact, const char **rep, size_t *rlen) {
    static const struct { const char *full; const char *short_t; } kTypes[] = {
        {"int", "i"}, {"float", "f"}, {"str", "s"}, {"bool", "b"},
        {"none", "n"}, {"any", "a"}, {"list", "ls"}, {"map", "mp"},
        {NULL, NULL}
    };
    for (int i = 0; kTypes[i].full; ++i) {
        const char *from = compact ? kTypes[i].full : kTypes[i].short_t;
        const char *to = compact ? kTypes[i].short_t : kTypes[i].full;
        if (strlen(from) == n && memcmp(from, in, n) == 0) {
            *rep = to;
            *rlen = strlen(to);
            return;
        }
    }
    *rep = in;
    *rlen = n;
}

static int ai_rewrite_types_fb(const char *in, int compact, FmtBuf *out) {
    char quote = 0;
    int map_or_idx = 0;
    for (size_t i = 0; in[i]; ) {
        char ch = in[i];
        if (quote) {
            if (!fb_putc(out, ch)) return 0;
            if (ch == '\\' && in[i + 1]) { if (!fb_putc(out, in[i + 1])) return 0; i += 2; continue; }
            if (ch == quote) quote = 0;
            i++;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; if (!fb_putc(out, ch)) return 0; i++; continue; }
        if (ch == '{' || ch == '[') { map_or_idx++; if (!fb_putc(out, ch)) return 0; i++; continue; }
        if ((ch == '}' || ch == ']') && map_or_idx > 0) { map_or_idx--; if (!fb_putc(out, ch)) return 0; i++; continue; }
        int is_arrow = (ch == '-' && in[i + 1] == '>');
        if (map_or_idx == 0 && (is_arrow || (ch == ':' && !ai_is_lambda_colon(in, i)))) {
            if (is_arrow) {
                if (compact) {
                    while (out->len > 0 && out->data[out->len - 1] == ' ') out->data[--out->len] = '\0';
                    if (!fb_putn(out, "->", 2)) return 0;
                } else {
                    if (out->len > 0 && out->data[out->len - 1] != ' ' && !fb_putc(out, ' ')) return 0;
                    if (!fb_putn(out, "-> ", 3)) return 0;
                }
                i += 2;
            } else {
                if (!fb_putc(out, ':')) return 0;
                i++;
            }
            size_t ws = i;
            while (in[i] == ' ' || in[i] == '\t') i++;
            if (isalpha((unsigned char)in[i]) || in[i] == '_') {
                size_t ts = i;
                while (isalnum((unsigned char)in[i]) || in[i] == '_') i++;
                size_t tl = i - ts, rlen = tl;
                const char *rep = in + ts;
                ai_type_lookup(in + ts, tl, compact, &rep, &rlen);
                char next = in[i];
                if (rlen != tl && (next == '\0' || next == ',' || next == ')' ||
                                   next == '=' || next == ' ' || next == '{')) {
                    if (!compact && !is_arrow && out->len > 0 && out->data[out->len - 1] == ':') {
                        if (!fb_putc(out, ' ')) return 0;
                    }
                    if (!fb_putn(out, rep, rlen)) return 0;
                    continue;
                }
                i = ws;
            } else {
                i = ws;
            }
            continue;
        }
        if (!fb_putc(out, ch)) return 0;
        i++;
    }
    return out->data ? 1 : fb_putn(out, "", 0);
}

static int ai_trim_eq_spaces_fb(const char *in, FmtBuf *out) {
    char quote = 0;
    for (size_t i = 0; in[i]; ++i) {
        char ch = in[i];
        if (quote) {
            if (!fb_putc(out, ch)) return 0;
            if (ch == '\\' && in[i + 1]) { if (!fb_putc(out, in[i + 1])) return 0; i++; }
            else if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; if (!fb_putc(out, ch)) return 0; continue; }
        if (ch == ' ' && in[i + 1] == '=') continue;
        if (ch == '=' && out->len > 0 && out->data[out->len - 1] == ' ') out->data[--out->len] = '\0';
        if (ch == ' ' && out->len > 0 && (out->data[out->len - 1] == '=' || out->data[out->len - 1] == ',')) continue;
        if (!fb_putc(out, ch)) return 0;
    }
    return out->data ? 1 : fb_putn(out, "", 0);
}

static int ai_compact_expr_fb(const char *in, FmtBuf *out) {
    FmtBuf tmp = {0};
    int ok = ai_rewrite_types_fb(in, 1, &tmp) && ai_trim_eq_spaces_fb(tmp.data, out);
    free(tmp.data);
    return ok;
}

/* Only treat K/Z immediately after '}' as catch/finally when delimited, so
 * identifiers like `Key()` or `Zero()` after a block never swallow `end`. */
static int ai_is_cont_after_close(const char *nx) {
    if (*nx == '|' || *nx == ':') return 1;
    if (*nx == 'K' || *nx == 'Z') {
        char c = nx[1];
        return c == ' ' || c == '{' || c == '\t' || c == '\0';
    }
    return 0;
}
