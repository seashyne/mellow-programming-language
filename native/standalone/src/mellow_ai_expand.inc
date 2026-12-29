/* Statement-level `@mai1` expansion helpers used by mellow_ai_decode.inc. */

int mellow_is_ai_source(const char *src, const char *path) {
    if (path) {
        size_t plen = strlen(path);
        if (plen >= 4 && strcmp(path + plen - 4, ".mai") == 0) return 1;
    }
    if (!src) return 0;
    while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') src++;
    return strncmp(src, "@mai1", 5) == 0 &&
           (src[5] == '\0' || src[5] == '\n' || src[5] == '\r' || src[5] == ' ' || src[5] == ';');
}

static int ai_expand_stmt_fb(const char *stmt, int top_kind, FmtBuf *out,
                             int *out_push_kind, int *out_indent_adj, int *out_pop_case) {
    *out_push_kind = 0;
    *out_indent_adj = 0;
    *out_pop_case = 0;
    size_t slen = strlen(stmt);
    while (slen > 0 && isspace((unsigned char)stmt[slen - 1])) slen--;
    if (slen >= 2 && strncmp(stmt, "I ", 2) == 0) {
        const char *ts = NULL; size_t tn = 0;
        ai_trim_slice(stmt + 2, slen - 2, &ts, &tn);
        if (ai_has_top_as(ts, tn)) return fb_puts(out, "import ") && fb_putn(out, ts, tn);
    }
    if ((slen >= 7 && strncmp(stmt, "import ", 7) == 0) ||
        (slen >= 4 && strncmp(stmt, "use ", 4) == 0) ||
        (slen >= 5 && strncmp(stmt, "need ", 5) == 0)) {
        return fb_putn(out, stmt, slen);
    }
    FmtBuf lam = {0}, exp = {0};
    if (!ai_expand_lambdas_fb(stmt, &lam) || !ai_rewrite_types_fb(lam.data, 0, &exp)) {
        free(lam.data); free(exp.data); return 0;
    }
    free(lam.data);
    while (exp.len > 0 && isspace((unsigned char)exp.data[exp.len - 1])) exp.data[--exp.len] = '\0';
    const char *s = exp.data;
    int ok = 1;

    if (strncmp(s, "EF ", 3) == 0) { ok = fb_puts(out, "export fn ") && fb_puts(out, s + 3); *out_push_kind = 1; }
    else if (strncmp(s, "F ", 2) == 0) { ok = fb_puts(out, "function ") && fb_puts(out, s + 2); *out_push_kind = 1; }
    else if (strncmp(s, "S ", 2) == 0) { ok = fb_puts(out, "struct ") && fb_puts(out, s + 2); *out_push_kind = 1; }
    else if (strncmp(s, "E ", 2) == 0) { ok = fb_puts(out, "enum ") && fb_puts(out, s + 2); *out_push_kind = 1; }
    else if (strncmp(s, "W ", 2) == 0) { ok = fb_puts(out, "while ") && fb_puts(out, s + 2); *out_push_kind = 1; }
    else if (strncmp(s, "M ", 2) == 0) { ok = fb_puts(out, "match ") && fb_puts(out, s + 2); *out_push_kind = 2; }
    else if (strcmp(s, "T") == 0) { ok = fb_puts(out, "try"); *out_push_kind = 5; }
    else if (strcmp(s, "K") == 0) { ok = fb_puts(out, "catch"); *out_indent_adj = -1; }
    else if (strncmp(s, "K ", 2) == 0) { ok = fb_puts(out, "catch ") && fb_puts(out, s + 2); *out_indent_adj = -1; }
    else if (strcmp(s, "Z") == 0) { ok = fb_puts(out, "finally"); *out_indent_adj = -1; }
    else if (s[0] == '?') {
        const char *r = s + 1; while (*r == ' ') r++;
        ok = fb_puts(out, "if ") && fb_puts(out, r); *out_push_kind = 4;
    } else if (s[0] == '|') {
        const char *r = s + 1; while (*r == ' ') r++;
        ok = fb_puts(out, "elif ") && fb_puts(out, r); *out_indent_adj = -1;
    } else if (strcmp(s, ":") == 0) {
        if (top_kind == 2 || top_kind == 3) {
            if (top_kind == 3) *out_pop_case = 1;
            ok = fb_puts(out, "else"); *out_push_kind = 3;
        } else {
            ok = fb_puts(out, "else"); *out_indent_adj = -1;
        }
    } else if (s[0] == '@') {
        const char *r = s + 1; while (*r == ' ') r++;
        ok = fb_puts(out, "for ") && fb_puts(out, r); *out_push_kind = 1;
    } else if (s[0] == '=' && (top_kind == 2 || top_kind == 3) && s[1] != '=') {
        const char *r = s + 1; while (*r == ' ') r++;
        if (top_kind == 3) *out_pop_case = 1;
        ok = fb_puts(out, "case ") && fb_puts(out, r); *out_push_kind = 3;
    } else if (strncmp(s, "L ", 2) == 0) { ok = fb_puts(out, "let ") && fb_puts(out, s + 2); }
    else if (strncmp(s, "C ", 2) == 0) { ok = fb_puts(out, "const ") && fb_puts(out, s + 2); }
    else if (strcmp(s, "R") == 0) { ok = fb_puts(out, "return"); }
    else if (strncmp(s, "R ", 2) == 0) { ok = fb_puts(out, "return ") && fb_puts(out, s + 2); }
    else if (strncmp(s, "! ", 2) == 0) { ok = fb_puts(out, "raise ") && fb_puts(out, s + 2); }
    else if (strcmp(s, "B") == 0) { ok = fb_puts(out, "break"); }
    else if (strcmp(s, "N") == 0) { ok = fb_puts(out, "continue"); }
    else if (s[0] == 'P' && s[1] == '(') { ok = fb_puts(out, "print") && fb_puts(out, s + 1); }
    else { ok = fb_puts(out, s); }
    free(exp.data);
    return ok;
}

static int ai_is_block_open_stmt(const char *s, size_t len, int top_k) {
    size_t i = 0;
    while (i < len && isspace((unsigned char)s[i])) i++;
    if (i >= len) return 0;
    const char *t = s + i;
    size_t r = len - i;
    if ((r >= 3 && memcmp(t, "EF ", 3) == 0) || (r >= 2 && memcmp(t, "F ", 2) == 0)) {
        return !ai_find_top_arrow(t, r, NULL);
    }
    return (r >= 2 && memcmp(t, "S ", 2) == 0) || (r >= 2 && memcmp(t, "E ", 2) == 0) ||
           (r >= 2 && memcmp(t, "W ", 2) == 0) || (r >= 2 && memcmp(t, "M ", 2) == 0) ||
           (r == 1 && (t[0] == 'T' || t[0] == 'K' || t[0] == 'Z' || t[0] == ':')) ||
           (r >= 2 && memcmp(t, "K ", 2) == 0) ||
           t[0] == '?' || t[0] == '|' || t[0] == '@' ||
           (t[0] == '=' && (top_k == 2 || top_k == 3) && (r < 2 || t[1] != '='));
}
