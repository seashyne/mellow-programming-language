/* AI Compact Mode decoder: `@mai1` compact brace dialect -> Human Clean `end`.
 * Tracks both 1-based line and column offsets (`smap` + `cmap`) so compile,
 * canonical, LSP, and runtime diagnostics map back to exact `.mai` positions. */

static int ai_push_loc(MIntBuf *smap, MIntBuf *cmap, int ln, int col) {
    return ib_push(smap, ln) && ib_push(cmap, col > 0 ? col : 1);
}

static int ai_flush_stmt_dyn(FmtBuf *raw, MIntBuf *smap, MIntBuf *cmap, FmtBuf *stmt,
                             int stmt_ai_line, int stmt_ai_col,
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
            int body_col = stmt_ai_col + (int)(bs - stmt->data);
            char *hcopy = copy_text(hs, hn), *bcopy = copy_text(bs, bn);
            FmtBuf hexp = {0}, blam = {0}, bexp = {0};
            int ok = hcopy && bcopy &&
                     ai_rewrite_types_fb(hcopy, 0, &hexp) &&
                     ai_expand_lambdas_fb(bcopy, &blam) &&
                     ai_rewrite_types_fb(blam.data, 0, &bexp) &&
                     fb_put_indent(raw, *sp) &&
                     fb_puts(raw, is_exp ? "export fn " : "function ") &&
                     fb_putn(raw, hexp.data, hexp.len) && fb_putc(raw, '\n') &&
                     ai_push_loc(smap, cmap, stmt_ai_line, stmt_ai_col) &&
                     fb_put_indent(raw, *sp + 1) && fb_puts(raw, "return ") &&
                     fb_putn(raw, bexp.data, bexp.len) && fb_putc(raw, '\n');
            int cur_ai = stmt_ai_line, cur_col = body_col;
            for (size_t k = 0; ok && k < bexp.len; ++k) {
                if (bexp.data[k] == '\n') { ok = ai_push_loc(smap, cmap, cur_ai, cur_col); cur_ai++; cur_col = 1; }
            }
            if (ok) ok = ai_push_loc(smap, cmap, cur_ai, cur_col) &&
                         fb_put_indent(raw, *sp) && fb_putn(raw, "end\n", 4) &&
                         ai_push_loc(smap, cmap, cur_ai, stmt_ai_col);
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
    int cur_ai = stmt_ai_line, cur_col = stmt_ai_col;
    for (size_t k = 0; ok && k < line.len; ++k) {
        if (line.data[k] == '\n') { ok = ai_push_loc(smap, cmap, cur_ai, cur_col); cur_ai++; cur_col = 1; }
    }
    if (ok) ok = ai_push_loc(smap, cmap, cur_ai, cur_col);
    free(line.data);
    if (!ok) return 0;
    if (line_has_code) *line_has_code = 1;
    if (open_brace && push_k > 0 && *sp < 64) stack[(*sp)++] = push_k;
    return 1;
}

int mellow_decode_ai_source_mapped_ex(const char *ai_src, char **out_text, size_t *out_len,
                                      int **out_line_map, int **out_col_map, size_t *out_line_count) {
    if (!ai_src || !out_text) return 0;
    const char *p = ai_src;
    int ai_line = 1, ai_col = 1;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
        if (*p == '\n') { ai_line++; ai_col = 1; }
        else if (*p != '\r') ai_col++;
        p++;
    }
    if (strncmp(p, "@mai1", 5) == 0) {
        p += 5; ai_col += 5;
        if (*p == '\r') p++;
        if (*p == '\n') { ai_line++; ai_col = 1; p++; }
        else if (*p == ';') { ai_col++; p++; }
    }

    FmtBuf raw = {0}, stmt = {0};
    MIntBuf smap = {0}, cmap = {0};
    int stack[64], sp = 0, expr_depth = 0, stmt_ai_line = ai_line, stmt_ai_col = ai_col, line_has_code = 0;
    char quote = 0;

    for (; *p; ++p) {
        char ch = *p;
        int cur_col = ai_col;
        if (ch == '\n') { /* updated when consumed below */ }
        else if (ch != '\r') ai_col++;

        if (!quote && expr_depth == 0 && !stmt.len && (ch == ' ' || ch == '\t')) continue;
        if (!stmt.len && ch != '\n' && ch != '\r' && ch != ' ' && ch != '\t') {
            stmt_ai_line = ai_line;
            stmt_ai_col = cur_col;
        }
        if (quote) {
            if (!fb_putc(&stmt, ch)) goto fail;
            if (ch == '\n') { ai_line++; ai_col = 1; line_has_code = 0; }
            if (ch == '\\' && p[1]) {
                p++;
                if (*p == '\n') { ai_line++; ai_col = 1; line_has_code = 0; }
                else if (*p != '\r') ai_col++;
                if (!fb_putc(&stmt, *p)) goto fail;
            } else if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; if (!fb_putc(&stmt, ch)) goto fail; continue; }
        if (ch == '#' && expr_depth > 0) {
            while (*p && *p != '\n' && *p != '\r') { if (!fb_putc(&stmt, *p++)) goto fail; ai_col++; }
            if (*p == '\r') {
                if (p[1] == '\n') p++;
                else continue;
            }
            if (*p == '\n') { if (!fb_putc(&stmt, '\n')) goto fail; ai_line++; ai_col = 1; line_has_code = 0; }
            if (!*p) break;
            continue;
        }
        if (ch == '#' && expr_depth == 0) {
            int cmt_line = ai_line, cmt_col = cur_col;
            if (!ai_flush_stmt_dyn(&raw, &smap, &cmap, &stmt, stmt_ai_line, stmt_ai_col, stack, &sp, 0, &line_has_code)) goto fail;
            if (line_has_code && raw.len > 0 && raw.data[raw.len - 1] == '\n') {
                raw.data[--raw.len] = '\0';
                if (!fb_putn(&raw, "  ", 2)) goto fail;
                while (*p && *p != '\n' && *p != '\r') { if (!fb_putc(&raw, *p++)) goto fail; ai_col++; }
                if (!fb_putc(&raw, '\n')) goto fail;
            } else {
                if (!fb_put_indent(&raw, sp)) goto fail;
                while (*p && *p != '\n' && *p != '\r') { if (!fb_putc(&raw, *p++)) goto fail; ai_col++; }
                if (!fb_putc(&raw, '\n') || !ai_push_loc(&smap, &cmap, cmt_line, cmt_col)) goto fail;
            }
            if (*p == '\r' && p[1] == '\n') p++;
            if (*p == '\n') { ai_line++; ai_col = 1; line_has_code = 0; }
            if (!*p) break;
            continue;
        }
        if (ch == '(' || ch == '[') { expr_depth++; if (!fb_putc(&stmt, ch)) goto fail; continue; }
        if ((ch == ')' || ch == ']') && expr_depth > 0) { expr_depth--; if (!fb_putc(&stmt, ch)) goto fail; continue; }
        if (ch == '{') {
            int top_k = sp > 0 ? stack[sp - 1] : 0;
            if (expr_depth == 0 && ai_is_block_open_stmt(stmt.data ? stmt.data : "", stmt.len, top_k)) {
                if (!ai_flush_stmt_dyn(&raw, &smap, &cmap, &stmt, stmt_ai_line, stmt_ai_col, stack, &sp, 1, &line_has_code)) goto fail;
                continue;
            }
            expr_depth++;
            if (!fb_putc(&stmt, ch)) goto fail;
            continue;
        }
        if (ch == '}') {
            if (expr_depth > 0) { expr_depth--; if (!fb_putc(&stmt, ch)) goto fail; continue; }
            if (!ai_flush_stmt_dyn(&raw, &smap, &cmap, &stmt, stmt_ai_line, stmt_ai_col, stack, &sp, 0, &line_has_code)) goto fail;
            const char *nx = p + 1;
            while (*nx == ' ' || *nx == '\t') nx++;
            int is_cont = ai_is_cont_after_close(nx);
            if (sp > 0 && stack[sp - 1] == 3) {
                sp--;
            } else if (!is_cont) {
                if (sp > 0) sp--;
                if (!fb_put_indent(&raw, sp) || !fb_putn(&raw, "end\n", 4) || !ai_push_loc(&smap, &cmap, ai_line, cur_col)) goto fail;
                line_has_code = 1;
            }
            continue;
        }
        if ((ch == ';' || ch == '\n') && expr_depth == 0) {
            if (!ai_flush_stmt_dyn(&raw, &smap, &cmap, &stmt, stmt_ai_line, stmt_ai_col, stack, &sp, 0, &line_has_code)) goto fail;
            if (ch == '\n') { ai_line++; ai_col = 1; line_has_code = 0; }
            continue;
        }
        if (ch == '\r') continue;
        if (ch == '\n') { ai_line++; ai_col = 1; line_has_code = 0; }
        if (!fb_putc(&stmt, ch)) goto fail;
    }
    if (!ai_flush_stmt_dyn(&raw, &smap, &cmap, &stmt, stmt_ai_line, stmt_ai_col, stack, &sp, 0, &line_has_code)) goto fail;
    free(stmt.data);
    *out_text = raw.data ? raw.data : copy_text("", 0);
    if (out_len) *out_len = raw.len;
    if (out_line_map) *out_line_map = smap.data; else free(smap.data);
    if (out_col_map) *out_col_map = cmap.data; else free(cmap.data);
    if (out_line_count) *out_line_count = smap.len;
    return *out_text != NULL;
fail:
    free(stmt.data);
    free(raw.data);
    free(smap.data);
    free(cmap.data);
    return 0;
}

int mellow_decode_ai_source_mapped(const char *ai_src, char **out_text, size_t *out_len,
                                   int **out_line_map, size_t *out_line_count) {
    return mellow_decode_ai_source_mapped_ex(ai_src, out_text, out_len, out_line_map, NULL, out_line_count);
}

int mellow_decode_ai_source(const char *ai_src, char **out_text, size_t *out_len) {
    return mellow_decode_ai_source_mapped_ex(ai_src, out_text, out_len, NULL, NULL, NULL);
}
