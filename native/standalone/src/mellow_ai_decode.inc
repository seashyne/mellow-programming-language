/* AI Compact Mode decoder: `@mai1` compact brace dialect -> Human Clean `end`.
 * Uses dynamic `FmtBuf`, emits 4-space indentation directly, validates `K`/`Z`
 * continuations strictly, and returns an exact `decoded_line -> ai_line` map. */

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
    FmtBuf exp = {0};
    if (!ai_rewrite_types_fb(stmt, 0, &exp)) { free(exp.data); return 0; }
    while (exp.len > 0 && isspace((unsigned char)exp.data[exp.len - 1])) exp.data[--exp.len] = '\0';
    const char *s = exp.data;
    int ok = 1;

    if (strncmp(s, "EF ", 3) == 0) { ok = fb_puts(out, "export function ") && fb_puts(out, s + 3); *out_push_kind = 1; }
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
    return (r >= 3 && memcmp(t, "EF ", 3) == 0) || (r >= 2 && memcmp(t, "F ", 2) == 0) ||
           (r >= 2 && memcmp(t, "S ", 2) == 0) || (r >= 2 && memcmp(t, "E ", 2) == 0) ||
           (r >= 2 && memcmp(t, "W ", 2) == 0) || (r >= 2 && memcmp(t, "M ", 2) == 0) ||
           (r == 1 && (t[0] == 'T' || t[0] == 'K' || t[0] == 'Z' || t[0] == ':')) ||
           (r >= 2 && memcmp(t, "K ", 2) == 0) ||
           t[0] == '?' || t[0] == '|' || t[0] == '@' ||
           (t[0] == '=' && (top_k == 2 || top_k == 3) && (r < 2 || t[1] != '='));
}

static int ai_flush_stmt_dyn(FmtBuf *raw, MIntBuf *smap, FmtBuf *stmt, int stmt_ai_line,
                             int *stack, int *sp, int open_brace) {
    if (!stmt->len) return 1;
    const char *t = stmt->data;
    while (*t && isspace((unsigned char)*t)) t++;
    if (!*t) { stmt->len = 0; stmt->data[0] = '\0'; return 1; }
    int top_k = *sp > 0 ? stack[*sp - 1] : 0;
    int push_k = 0, ind_adj = 0, pop_case = 0;
    FmtBuf line = {0};
    int ok = ai_expand_stmt_fb(t, top_k, &line, &push_k, &ind_adj, &pop_case);
    stmt->len = 0;
    stmt->data[0] = '\0';
    if (!ok) { free(line.data); return 0; }
    if (pop_case && *sp > 0 && stack[*sp - 1] == 3) (*sp)--;
    int depth = *sp + ind_adj;
    if (depth < 0) depth = 0;
    ok = fb_put_indent(raw, depth) && fb_putn(raw, line.data, line.len) &&
         fb_putc(raw, '\n') && ib_push(smap, stmt_ai_line);
    free(line.data);
    if (!ok) return 0;
    if (open_brace && push_k > 0 && *sp < 64) stack[(*sp)++] = push_k;
    return 1;
}

int mellow_decode_ai_source_mapped(const char *ai_src, char **out_text, size_t *out_len,
                                   int **out_line_map, size_t *out_line_count) {
    if (!ai_src || !out_text) return 0;
    const char *p = ai_src;
    int ai_line = 1;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        if (*p == '\n') ai_line++;
        p++;
    }
    if (strncmp(p, "@mai1", 5) == 0) {
        p += 5;
        if (*p == '\r') p++;
        if (*p == '\n') { ai_line++; p++; }
        else if (*p == ';') p++;
    }

    FmtBuf raw = {0}, stmt = {0};
    MIntBuf smap = {0};
    int stack[64], sp = 0, expr_depth = 0, stmt_ai_line = ai_line;
    char quote = 0;

    for (; *p; ++p) {
        char ch = *p;
        if (!stmt.len && ch != '\n' && ch != '\r' && ch != ' ' && ch != '\t') stmt_ai_line = ai_line;
        if (quote) {
            if (!fb_putc(&stmt, ch)) goto fail;
            if (ch == '\n') ai_line++;
            if (ch == '\\' && p[1]) {
                p++;
                if (*p == '\n') ai_line++;
                if (!fb_putc(&stmt, *p)) goto fail;
            } else if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; if (!fb_putc(&stmt, ch)) goto fail; continue; }
        if (ch == '#' && expr_depth == 0) {
            int cmt_line = ai_line;
            if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 0)) goto fail;
            if (!fb_put_indent(&raw, sp)) goto fail;
            while (*p && *p != '\n' && *p != '\r') { if (!fb_putc(&raw, *p++)) goto fail; }
            if (!fb_putc(&raw, '\n') || !ib_push(&smap, cmt_line)) goto fail;
            if (*p == '\r' && p[1] == '\n') p++;
            if (*p == '\n') ai_line++;
            if (!*p) break;
            continue;
        }
        if (ch == '(' || ch == '[') { expr_depth++; if (!fb_putc(&stmt, ch)) goto fail; continue; }
        if ((ch == ')' || ch == ']') && expr_depth > 0) { expr_depth--; if (!fb_putc(&stmt, ch)) goto fail; continue; }
        if (ch == '{') {
            int top_k = sp > 0 ? stack[sp - 1] : 0;
            if (expr_depth == 0 && ai_is_block_open_stmt(stmt.data ? stmt.data : "", stmt.len, top_k)) {
                if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 1)) goto fail;
                continue;
            }
            expr_depth++;
            if (!fb_putc(&stmt, ch)) goto fail;
            continue;
        }
        if (ch == '}') {
            if (expr_depth > 0) { expr_depth--; if (!fb_putc(&stmt, ch)) goto fail; continue; }
            if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 0)) goto fail;
            const char *nx = p + 1;
            while (*nx == ' ' || *nx == '\t') nx++;
            int is_cont = ai_is_cont_after_close(nx);
            if (sp > 0 && stack[sp - 1] == 3) {
                sp--;
            } else if (!is_cont) {
                if (sp > 0) sp--;
                if (!fb_put_indent(&raw, sp) || !fb_putn(&raw, "end\n", 4) || !ib_push(&smap, ai_line)) goto fail;
            }
            continue;
        }
        if ((ch == ';' || ch == '\n') && expr_depth == 0) {
            if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 0)) goto fail;
            if (ch == '\n') ai_line++;
            continue;
        }
        if (ch == '\r') continue;
        if (ch == '\n') ai_line++;
        if (!fb_putc(&stmt, ch)) goto fail;
    }
    if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 0)) goto fail;
    free(stmt.data);
    *out_text = raw.data ? raw.data : copy_text("", 0);
    if (out_len) *out_len = raw.len;
    if (out_line_map) *out_line_map = smap.data;
    else free(smap.data);
    if (out_line_count) *out_line_count = smap.len;
    return *out_text != NULL;
fail:
    free(stmt.data);
    free(raw.data);
    free(smap.data);
    return 0;
}

int mellow_decode_ai_source(const char *ai_src, char **out_text, size_t *out_len) {
    return mellow_decode_ai_source_mapped(ai_src, out_text, out_len, NULL, NULL);
}
