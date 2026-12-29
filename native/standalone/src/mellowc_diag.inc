/* Rust-style source snippet + caret (`^`) diagnostics for syntax errors.
 * Preserves the first line `path:line:col: syntax error: message` for tooling
 * and tests, then appends the offending source line and column pointer. */

static int diag_extract_line(const char *src, int target_line, char *buf, size_t cap) {
    if (!src || target_line < 1 || !buf || cap < 2) return 0;
    int cur = 1;
    const char *p = src, *ls = src;
    while (*p) {
        if (*p == '\n') {
            if (cur == target_line) {
                size_t n = (size_t)(p - ls);
                if (n > 0 && ls[n - 1] == '\r') n--;
                if (n >= cap) n = cap - 1;
                memcpy(buf, ls, n);
                buf[n] = '\0';
                return 1;
            }
            cur++;
            ls = p + 1;
        }
        p++;
    }
    if (cur == target_line) {
        size_t n = (size_t)(p - ls);
        if (n > 0 && ls[n - 1] == '\r') n--;
        if (n >= cap) n = cap - 1;
        memcpy(buf, ls, n);
        buf[n] = '\0';
        return 1;
    }
    return 0;
}

int diag_compute_col(Compiler *c, int line_num, const char *expr_text, const char *tok_start) {
    int expr_off = 0;
    if (expr_text && tok_start && tok_start >= expr_text)
        expr_off = (int)(tok_start - expr_text);
    char line_buf[256];
    if (diag_extract_line(c->source_text, line_num, line_buf, sizeof(line_buf))) {
        if (expr_text && expr_text[0]) {
            const char *found = strstr(line_buf, expr_text);
            if (found) return (int)(found - line_buf) + expr_off + 1;
        }
        int lead = 0;
        while (line_buf[lead] == ' ' || line_buf[lead] == '\t') lead++;
        if (expr_off > 0) return lead + expr_off + 1;
        return lead + 1;
    }
    return expr_off > 0 ? expr_off + 1 : 1;
}

static int diag_refine_ai_col(const char *dec_src, int dec_line, int dec_col,
                              const char *ai_src, int ai_line, int base_col) {
    if (base_col < 1) base_col = 1;
    if (!dec_src || !ai_src || dec_col <= 1) return base_col;
    char dec_buf[256], ai_buf[512];
    if (!diag_extract_line(dec_src, dec_line, dec_buf, sizeof(dec_buf)) ||
        !diag_extract_line(ai_src, ai_line, ai_buf, sizeof(ai_buf))) return base_col;
    size_t dlen = strlen(dec_buf), alen = strlen(ai_buf);
    if ((size_t)(dec_col - 1) >= dlen || (size_t)(base_col - 1) >= alen) return base_col;
    const char *tok = dec_buf + (dec_col - 1);
    size_t tlen = 0;
    if (isalpha((unsigned char)*tok) || *tok == '_') {
        while (isalnum((unsigned char)tok[tlen]) || tok[tlen] == '_') tlen++;
    } else if (*tok && !isspace((unsigned char)*tok)) {
        tlen = 1;
    }
    if (tlen == 0 || tlen >= 64) return base_col;
    char needle[64];
    memcpy(needle, tok, tlen);
    needle[tlen] = '\0';
    const char *search = ai_buf + (base_col - 1);
    const char *semi = strchr(search, ';');
    const char *hit = strstr(search, needle);
    if (hit && (!semi || hit < semi)) return (int)(hit - ai_buf) + 1;
    return base_col;
}

void set_error_at(Compiler *c, int line, int col, const char *message) {
    if (!c || !c->error || !c->error_cap || c->error[0]) return;
    if (line < 1) line = 1;
    if (col < 1) col = 1;
    const char *snippet_src = c->source_text;
    if (c->ai_line_map) {
        int idx = line - c->ai_line_offset - 1;
        if (idx >= 0 && (size_t)idx < c->ai_line_count) {
            int ai_ln = c->ai_line_map[idx];
            int base_col = c->ai_col_map ? c->ai_col_map[idx] : 1;
            col = diag_refine_ai_col(c->source_text, line, col, c->ai_source_text, ai_ln, base_col);
            line = ai_ln;
            if (c->ai_source_text) snippet_src = c->ai_source_text;
        }
    }
    const char *name = c->source_name ? c->source_name : "<memory>";
    int written = snprintf(c->error, c->error_cap, "%s:%d:%d: syntax error: %s",
                           name, line, col, message);
    if (written < 0 || (size_t)written >= c->error_cap) return;

    char line_buf[180];
    if (!diag_extract_line(snippet_src, line, line_buf, sizeof(line_buf))) return;

    char num_str[16];
    int nw = snprintf(num_str, sizeof(num_str), "%d", line);
    if (nw < 1) return;
    int pad = nw < 3 ? 3 : nw;
    int line_len = (int)strlen(line_buf);
    int caret = col - 1;
    if (caret < 0) caret = 0;
    if (caret > line_len) caret = line_len;
    if (caret > 160) caret = 160;

    size_t pos = (size_t)written;
    size_t rem = c->error_cap - pos;
    int hdr = snprintf(c->error + pos, rem, "\n  %*d | %s\n  %*s | ", pad, line, line_buf, pad, "");
    if (hdr < 0 || (size_t)hdr >= rem) { c->error[pos] = '\0'; return; }
    pos += (size_t)hdr;
    rem = c->error_cap - pos;
    if ((size_t)(caret + 2) > rem) { c->error[written] = '\0'; return; }
    for (int i = 0; i < caret; ++i) c->error[pos++] = (line_buf[i] == '\t') ? '\t' : ' ';
    c->error[pos++] = '^';
    c->error[pos] = '\0';
}

void set_error(Compiler *c, const char *message) {
    int col = c ? c->current_col : 1;
    if (col < 1 && c && c->source_text) {
        col = diag_compute_col(c, c->current_line, NULL, NULL);
    }
    set_error_at(c, c ? c->current_line : 1, col > 0 ? col : 1, message);
}
