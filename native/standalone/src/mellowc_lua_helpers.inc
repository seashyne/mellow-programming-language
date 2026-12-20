/* Lua + Python hybrid block normalizer.
 * Converts explicit Lua-style blocks (`then`/`do`/`elseif`/`end`, bare
 * `fn`/`def`/`struct`/`enum`/`match`/`try`/`catch`/`finally`/`repeat`,
 * single-line `if ... then ... [else ...] end`, `while ... do ... end`,
 * `for ... do ... end`, `fn name(...) ... end`) into canonical 4-space
 * indented Mellow lines. Pure Python indentation files pass through unchanged. */

typedef enum {
    LBLK_FN = 1,
    LBLK_STRUCT,
    LBLK_ENUM,
    LBLK_IF,
    LBLK_LOOP,
    LBLK_MATCH,
    LBLK_CASE,
    LBLK_TRY,
    LBLK_REPEAT
} LuaBlkKind;

typedef struct {
    LuaBlkKind kind;
    int emit_indent;
    int raw_indent;
    int body_raw;
} LuaBlkFrame;

typedef struct {
    SourceLine *lines;
    int count;
    int cap;
} LineBuf;

static int lb_push(LineBuf *b, const char *text, int indent, int number) {
    if (b->count >= b->cap) {
        int next = b->cap ? b->cap * 2 : 64;
        SourceLine *g = (SourceLine *)realloc(b->lines, sizeof(*g) * (size_t)next);
        if (!g) return 0;
        b->lines = g;
        b->cap = next;
    }
    size_t len = strlen(text);
    char *buf = (char *)malloc((size_t)indent + len + 1u);
    if (!buf) return 0;
    if (indent > 0) memset(buf, ' ', (size_t)indent);
    memcpy(buf + indent, text, len + 1u);
    b->lines[b->count++] = (SourceLine){buf, indent, number};
    return 1;
}

static void lb_free(LineBuf *b) {
    for (int i = 0; i < b->count; ++i) free(b->lines[i].text);
    free(b->lines);
    b->lines = NULL;
    b->count = b->cap = 0;
}

static int lb_word_end(const char *s, const char *kw) {
    size_t n = strlen(kw), slen = strlen(s);
    if (slen < n) return 0;
    if (strcmp(s + slen - n, kw) != 0) return 0;
    return slen == n || isspace((unsigned char)s[slen - n - 1]);
}

static const char *lb_find_word(const char *s, const char *kw) {
    size_t n = strlen(kw);
    int depth = 0;
    char quote = 0;
    for (const char *p = s; *p; ++p) {
        if (quote) {
            if (*p == '\\' && p[1]) { p++; continue; }
            if (*p == quote) quote = 0;
            continue;
        }
        if (*p == '"' || *p == '\'') { quote = *p; continue; }
        if (*p == '(' || *p == '[' || *p == '{') { depth++; continue; }
        if (*p == ')' || *p == ']' || *p == '}') { if (depth > 0) depth--; continue; }
        if (depth == 0 && strncmp(p, kw, n) == 0) {
            int ok_l = (p == s) || (!isalnum((unsigned char)p[-1]) && p[-1] != '_');
            int ok_r = !p[n] || (!isalnum((unsigned char)p[n]) && p[n] != '_');
            if (ok_l && ok_r) return p;
        }
    }
    return NULL;
}

static char *lb_rstrip_dup(const char *s, size_t len) {
    while (len > 0 && isspace((unsigned char)s[len - 1])) len--;
    return copy_text(s, len);
}

static int lb_has_top_colon(const char *s) {
    int depth = 0;
    char quote = 0;
    for (const char *p = s; *p; ++p) {
        if (quote) {
            if (*p == '\\' && p[1]) { p++; continue; }
            if (*p == quote) quote = 0;
            continue;
        }
        if (*p == '"' || *p == '\'') { quote = *p; continue; }
        if (*p == '(' || *p == '[' || *p == '{') { depth++; continue; }
        if (*p == ')' || *p == ']' || *p == '}') { if (depth > 0) depth--; continue; }
        if (depth == 0 && *p == ':') return 1;
    }
    return 0;
}

static int lb_is_bare_decl(const char *t, LuaBlkKind *out_kind) {
    if (starts(t, "fn ") || starts(t, "def ") || starts(t, "function ") ||
        starts(t, "skill ") || starts(t, "export def ") || starts(t, "export fn ")) {
        const char *rp = strrchr(t, ')');
        if (rp && strchr(rp, ':')) return 0;
        *out_kind = LBLK_FN;
        return 1;
    }
    if (starts(t, "struct ")) { *out_kind = LBLK_STRUCT; return strchr(t + 7, ':') == NULL; }
    if (starts(t, "enum ")) { *out_kind = LBLK_ENUM; return strchr(t + 5, ':') == NULL; }
    if (starts(t, "match ")) { *out_kind = LBLK_MATCH; return 1; }
    if (is_word_cmd(t, "try")) { *out_kind = LBLK_TRY; return 1; }
    if (is_word_cmd(t, "repeat")) { *out_kind = LBLK_REPEAT; return 1; }
    return 0;
}

static int lb_emit_with_colon(LineBuf *out, const char *s, size_t slen, int indent, int num) {
    while (slen > 0 && isspace((unsigned char)s[slen - 1])) slen--;
    char *buf = (char *)malloc(slen + 2u);
    if (!buf) return 0;
    memcpy(buf, s, slen);
    buf[slen] = ':';
    buf[slen + 1] = '\0';
    int ok = lb_push(out, buf, indent, num);
    free(buf);
    return ok;
}

static int lb_try_single_line_lua(LineBuf *out, const char *t, int indent, int num, int *handled) {
    *handled = 0;
    if (!lb_word_end(t, "end")) return 1;
    size_t body_end = strlen(t) - 3;
    while (body_end > 0 && isspace((unsigned char)t[body_end - 1])) body_end--;
    char *inner = copy_text(t, body_end);
    if (!inner) return 0;

    if (starts(inner, "if ") || starts(inner, "check ")) {
        const char *then_p = lb_find_word(inner, "then");
        if (then_p) {
            int ok = lb_emit_with_colon(out, inner, (size_t)(then_p - inner), indent, num);
            const char *after = trim((char *)then_p + 4);
            const char *else_p = lb_find_word(after, "else");
            if (ok && else_p) {
                char *b1 = lb_rstrip_dup(after, (size_t)(else_p - after));
                char *b2 = lb_rstrip_dup(trim((char *)else_p + 4), strlen(trim((char *)else_p + 4)));
                ok = b1 && b2 && lb_push(out, b1, indent + 4, num) &&
                     lb_push(out, "else:", indent, num) && lb_push(out, b2, indent + 4, num);
                free(b1); free(b2);
            } else if (ok && *after) {
                ok = lb_push(out, after, indent + 4, num);
            }
            free(inner); *handled = 1; return ok;
        }
    }
    if (starts(inner, "while ") || starts(inner, "for ")) {
        const char *do_p = lb_find_word(inner, "do");
        if (do_p) {
            int ok = lb_emit_with_colon(out, inner, (size_t)(do_p - inner), indent, num);
            const char *after = trim((char *)do_p + 2);
            if (ok && *after) ok = lb_push(out, after, indent + 4, num);
            free(inner); *handled = 1; return ok;
        }
    }
    LuaBlkKind k = LBLK_FN;
    if (lb_is_bare_decl(inner, &k) && k == LBLK_FN) {
        const char *rp = strrchr(inner, ')');
        if (rp) {
            const char *scan = rp + 1;
            while (*scan && isspace((unsigned char)*scan)) scan++;
            if (starts(scan, "->")) {
                scan += 2;
                while (*scan && isspace((unsigned char)*scan)) scan++;
                while (*scan && (isalnum((unsigned char)*scan) || *scan == '_' || *scan == '[' || *scan == ']')) scan++;
                while (*scan && isspace((unsigned char)*scan)) scan++;
            }
            if (*scan && *scan != ':') {
                int ok = lb_emit_with_colon(out, inner, (size_t)(scan - inner), indent, num) &&
                         lb_push(out, scan, indent + 4, num);
                free(inner); *handled = 1; return ok;
            }
        }
    }
    free(inner);
    return 1;
}
