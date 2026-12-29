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

static int ai_flush_stmt_dyn(FmtBuf *raw, MIntBuf *smap, FmtBuf *stmt, int stmt_ai_line,
                             int *stack, int *sp, int open_brace, int *line_has_code) {
    if (!stmt->len) return 1;
    const char *t = stmt->data;
    while (*t && isspace((unsigned char)*t)) t++;
    if (!*t) { stmt->len = 0; stmt->data[0] = '\0'; return 1; }
    size_t tlen = strlen(t);
    while (tlen > 0 && isspace((unsigned char)t[tlen - 1])) tlen--;
    size_t arrow = 0;
    if (((tlen >= 3 && strncmp(t, "EF ", 3) == 0) || (tlen >= 2 && strncmp(t, "F ", 2) == 0)) &&
        ai_find_top_arrow(t, tlen, &arrow)) {
        int is_exp = (t[0] == 'E');
        size_t h_off = is_exp ? 3 : 2;
        const char *hs = NULL, *bs = NULL;
        size_t hn = 0, bn = 0;
        ai_trim_slice(t + h_off, arrow - h_off, &hs, &hn);
        ai_trim_slice(t + arrow + 2, tlen - (arrow + 2), &bs, &bn);
        if (hn > 0 && bn > 0) {
            char *hcopy = copy_text(hs, hn), *bcopy = copy_text(bs, bn);
            FmtBuf hexp = {0}, blam = {0}, bexp = {0};
            int ok = hcopy && bcopy &&
                     ai_rewrite_types_fb(hcopy, 0, &hexp) &&
                     ai_expand_lambdas_fb(bcopy, &blam) &&
                     ai_rewrite_types_fb(blam.data, 0, &bexp) &&
                     fb_put_indent(raw, *sp) &&
                     fb_puts(raw, is_exp ? "export fn " : "function ") &&
                     fb_putn(raw, hexp.data, hexp.len) && fb_putc(raw, '\n') &&
                     ib_push(smap, stmt_ai_line) &&
                     fb_put_indent(raw, *sp + 1) && fb_puts(raw, "return ") &&
                     fb_putn(raw, bexp.data, bexp.len) && fb_putc(raw, '\n');
            int cur_ai = stmt_ai_line;
            for (size_t k = 0; ok && k < bexp.len; ++k) {
                if (bexp.data[k] == '\n') { ok = ib_push(smap, cur_ai); cur_ai++; }
            }
            if (ok) ok = ib_push(smap, cur_ai) &&
                         fb_put_indent(raw, *sp) && fb_putn(raw, "end\n", 4) &&
                         ib_push(smap, cur_ai);
            free(hcopy); free(bcopy); free(hexp.data); free(blam.data); free(bexp.data);
            stmt->len = 0; stmt->data[0] = '\0';
            if (ok && line_has_code) *line_has_code = 1;
            return ok;
        }
    }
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
    ok = fb_put_indent(raw, depth) && fb_putn(raw, line.data, line.len) && fb_putc(raw, '\n');
    int cur_ai = stmt_ai_line;
    for (size_t k = 0; ok && k < line.len; ++k) {
        if (line.data[k] == '\n') { ok = ib_push(smap, cur_ai); cur_ai++; }
    }
    if (ok) ok = ib_push(smap, cur_ai);
    free(line.data);
    if (!ok) return 0;
    if (line_has_code) *line_has_code = 1;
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
    int stack[64], sp = 0, expr_depth = 0, stmt_ai_line = ai_line, line_has_code = 0;
    char quote = 0;

    for (; *p; ++p) {
        char ch = *p;
        if (!quote && expr_depth == 0 && !stmt.len && (ch == ' ' || ch == '\t')) continue;
        if (!stmt.len && ch != '\n' && ch != '\r' && ch != ' ' && ch != '\t') stmt_ai_line = ai_line;
        if (quote) {
            if (!fb_putc(&stmt, ch)) goto fail;
            if (ch == '\n') { ai_line++; line_has_code = 0; }
            if (ch == '\\' && p[1]) {
                p++;
                if (*p == '\n') { ai_line++; line_has_code = 0; }
                if (!fb_putc(&stmt, *p)) goto fail;
            } else if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; if (!fb_putc(&stmt, ch)) goto fail; continue; }
        if (ch == '#' && expr_depth > 0) {
            while (*p && *p != '\n' && *p != '\r') { if (!fb_putc(&stmt, *p++)) goto fail; }
            if (*p == '\r') {
                if (p[1] == '\n') p++;
                else continue;
            }
            if (*p == '\n') { if (!fb_putc(&stmt, '\n')) goto fail; ai_line++; line_has_code = 0; }
            if (!*p) break;
            continue;
        }
        if (ch == '#' && expr_depth == 0) {
            int cmt_line = ai_line;
            if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 0, &line_has_code)) goto fail;
            if (line_has_code && raw.len > 0 && raw.data[raw.len - 1] == '\n') {
                raw.data[--raw.len] = '\0';
                if (!fb_putn(&raw, "  ", 2)) goto fail;
                while (*p && *p != '\n' && *p != '\r') { if (!fb_putc(&raw, *p++)) goto fail; }
                if (!fb_putc(&raw, '\n')) goto fail;
            } else {
                if (!fb_put_indent(&raw, sp)) goto fail;
                while (*p && *p != '\n' && *p != '\r') { if (!fb_putc(&raw, *p++)) goto fail; }
                if (!fb_putc(&raw, '\n') || !ib_push(&smap, cmt_line)) goto fail;
            }
            if (*p == '\r' && p[1] == '\n') p++;
            if (*p == '\n') { ai_line++; line_has_code = 0; }
            if (!*p) break;
            continue;
        }
        if (ch == '(' || ch == '[') { expr_depth++; if (!fb_putc(&stmt, ch)) goto fail; continue; }
        if ((ch == ')' || ch == ']') && expr_depth > 0) { expr_depth--; if (!fb_putc(&stmt, ch)) goto fail; continue; }
        if (ch == '{') {
            int top_k = sp > 0 ? stack[sp - 1] : 0;
            if (expr_depth == 0 && ai_is_block_open_stmt(stmt.data ? stmt.data : "", stmt.len, top_k)) {
                if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 1, &line_has_code)) goto fail;
                continue;
            }
            expr_depth++;
            if (!fb_putc(&stmt, ch)) goto fail;
            continue;
        }
        if (ch == '}') {
            if (expr_depth > 0) { expr_depth--; if (!fb_putc(&stmt, ch)) goto fail; continue; }
            if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 0, &line_has_code)) goto fail;
            const char *nx = p + 1;
            while (*nx == ' ' || *nx == '\t') nx++;
            int is_cont = ai_is_cont_after_close(nx);
            if (sp > 0 && stack[sp - 1] == 3) {
                sp--;
            } else if (!is_cont) {
                if (sp > 0) sp--;
                if (!fb_put_indent(&raw, sp) || !fb_putn(&raw, "end\n", 4) || !ib_push(&smap, ai_line)) goto fail;
                line_has_code = 1;
            }
            continue;
        }
        if ((ch == ';' || ch == '\n') && expr_depth == 0) {
            if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 0, &line_has_code)) goto fail;
            if (ch == '\n') { ai_line++; line_has_code = 0; }
            continue;
        }
        if (ch == '\r') continue;
        if (ch == '\n') { ai_line++; line_has_code = 0; }
        if (!fb_putc(&stmt, ch)) goto fail;
    }
    if (!ai_flush_stmt_dyn(&raw, &smap, &stmt, stmt_ai_line, stack, &sp, 0, &line_has_code)) goto fail;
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
