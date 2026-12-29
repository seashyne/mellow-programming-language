/* Item 4 & Item 5 AI Compact Mode helpers:
 *   - `ai_compact_spaces_fb`: ambiguity-safe operator/punctuation compaction
 *   - `ai_compact_lambdas_fb` / `ai_expand_lambdas_fb`: `(params)=>body` lambdas
 *   - `ai_has_top_as` / `ai_find_top_arrow`: import & single-expr function helpers
 *   - `ai_compact_expr_fb`: unified expression compaction pipeline */

static int ai_is_ident_str(const char *s, size_t n) {
    if (n == 0 || !(isalpha((unsigned char)s[0]) || s[0] == '_')) return 0;
    for (size_t i = 1; i < n; ++i) {
        if (!isalnum((unsigned char)s[i]) && s[i] != '_') return 0;
    }
    return 1;
}

static int ai_is_valid_param_list(const char *s, size_t len) {
    while (len > 0 && (*s == ' ' || *s == '\t')) { s++; len--; }
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t')) len--;
    if (len == 0) return 1;
    size_t i = 0;
    while (i < len) {
        size_t seg_start = i;
        while (i < len && s[i] != ',') i++;
        const char *seg = s + seg_start;
        size_t slen = i - seg_start;
        while (slen > 0 && (*seg == ' ' || *seg == '\t')) { seg++; slen--; }
        while (slen > 0 && (seg[slen - 1] == ' ' || seg[slen - 1] == '\t')) slen--;
        if (slen == 0) return 0;
        const char *colon = memchr(seg, ':', slen);
        if (colon) {
            size_t nlen = (size_t)(colon - seg);
            while (nlen > 0 && (seg[nlen - 1] == ' ' || seg[nlen - 1] == '\t')) nlen--;
            const char *ty = colon + 1;
            size_t tlen = slen - (size_t)(ty - seg);
            while (tlen > 0 && (*ty == ' ' || *ty == '\t')) { ty++; tlen--; }
            if (!ai_is_ident_str(seg, nlen) || !ai_is_ident_str(ty, tlen)) return 0;
        } else if (!ai_is_ident_str(seg, slen)) {
            return 0;
        }
        if (i < len && s[i] == ',') {
            i++;
            if (i == len) return 0;
        }
    }
    return 1;
}

static int ai_has_top_as(const char *s, size_t len) {
    char quote = 0;
    for (size_t i = 0; i < len; ++i) {
        char ch = s[i];
        if (quote) {
            if (ch == '\\' && i + 1 < len) { i++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if ((ch == ' ' || ch == '\t') && i + 3 < len &&
            s[i + 1] == 'a' && s[i + 2] == 's' &&
            (s[i + 3] == ' ' || s[i + 3] == '\t')) return 1;
    }
    return 0;
}

static int ai_find_top_arrow(const char *s, size_t len, size_t *out_pos) {
    char quote = 0;
    int depth = 0;
    for (size_t i = 0; i < len; ++i) {
        char ch = s[i];
        if (quote) {
            if (ch == '\\' && i + 1 < len) { i++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '(' || ch == '[' || ch == '{') { depth++; continue; }
        if ((ch == ')' || ch == ']' || ch == '}') && depth > 0) { depth--; continue; }
        if (depth == 0 && ch == '=' && i + 1 < len && s[i + 1] == '>') {
            if (out_pos) *out_pos = i;
            return 1;
        }
    }
    return 0;
}

static int ai_ends_with_kw(const FmtBuf *out) {
    static const char *kws[] = {
        "in", "if", "elif", "else", "for", "while", "return",
        "let", "const", "and", "or", "not", "case", "match",
        "catch", "raise", "as", NULL
    };
    for (int k = 0; kws[k]; ++k) {
        size_t n = strlen(kws[k]);
        if (out->len >= n && memcmp(out->data + out->len - n, kws[k], n) == 0) {
            if (out->len == n) return 1;
            char prev = out->data[out->len - n - 1];
            if (!isalnum((unsigned char)prev) && prev != '_' && prev != '.') return 1;
        }
    }
    return 0;
}

static int ai_is_op_left(const char *s, size_t j) {
    char c = s[j];
    if (c == '!') return s[j + 1] == '=';
    return strchr("+-*/%<>&|^,=:", c) != NULL;
}

static int ai_is_op_right(const FmtBuf *out) {
    if (out->len == 0) return 0;
    return strchr("+-*/%<>&|^,=:", out->data[out->len - 1]) != NULL;
}

static int ai_space_ambiguous(char prev, char next) {
    if (prev == '-' && (next == '-' || next == '>')) return 1;
    if (prev == '/' && next == '/') return 1;
    if (prev == '*' && next == '*') return 1;
    if (prev == '!' && next == '=') return 1;
    if (prev == '<' && (next == '<' || next == '=')) return 1;
    if (prev == '>' && (next == '>' || next == '=')) return 1;
    if (prev == '=' && (next == '=' || next == '>')) return 1;
    if (strchr("+-*/%&|^", prev) && next == '=') return 1;
    return 0;
}

static int ai_compact_spaces_fb(const char *in, FmtBuf *out) {
    char quote = 0;
    for (size_t i = 0; in[i]; ) {
        char ch = in[i];
        if (quote) {
            if (!fb_putc(out, ch)) return 0;
            if (ch == '\\' && in[i + 1]) {
                if (!fb_putc(out, in[i + 1])) return 0;
                i += 2; continue;
            }
            if (ch == quote) quote = 0;
            i++; continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            if (!fb_putc(out, ch)) return 0;
            i++; continue;
        }
        if (ch == ' ' || ch == '\t') {
            size_t j = i;
            while (in[j] == ' ' || in[j] == '\t') j++;
            if (out->len > 0 && in[j] != '\0') {
                char prev = out->data[out->len - 1];
                char next = in[j];
                int strip = (ai_is_op_right(out) ||
                             (ai_is_op_left(in, j) && !ai_ends_with_kw(out))) &&
                            !ai_space_ambiguous(prev, next);
                if (!strip && !fb_putc(out, ' ')) return 0;
            }
            i = j; continue;
        }
        if (!fb_putc(out, ch)) return 0;
        i++;
    }
    return out->data ? 1 : fb_putn(out, "", 0);
}

static int ai_compact_lambdas_fb(const char *in, FmtBuf *out) {
    char quote = 0;
    for (size_t i = 0; in[i]; ) {
        char ch = in[i];
        if (quote) {
            if (!fb_putc(out, ch)) return 0;
            if (ch == '\\' && in[i + 1]) {
                if (!fb_putc(out, in[i + 1])) return 0;
                i += 2; continue;
            }
            if (ch == quote) quote = 0;
            i++; continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            if (!fb_putc(out, ch)) return 0;
            i++; continue;
        }
        int boundary = (i == 0) || (!isalnum((unsigned char)in[i - 1]) &&
                                    in[i - 1] != '_' && in[i - 1] != '.');
        if (boundary) {
            size_t kw = 0;
            if (strncmp(in + i, "fn", 2) == 0 &&
                !isalnum((unsigned char)in[i + 2]) && in[i + 2] != '_') kw = 2;
            else if (strncmp(in + i, "skill", 5) == 0 &&
                     !isalnum((unsigned char)in[i + 5]) && in[i + 5] != '_') kw = 5;
            if (kw) {
                size_t k = i + kw;
                while (in[k] == ' ' || in[k] == '\t') k++;
                if (in[k] == '(') {
                    size_t ps = k + 1, j = ps;
                    while (in[j] && in[j] != ')' && in[j] != '(' && in[j] != '"' && in[j] != '\'') j++;
                    if (in[j] == ')' && ai_is_valid_param_list(in + ps, j - ps)) {
                        size_t c = j + 1;
                        while (in[c] == ' ' || in[c] == '\t') c++;
                        if (in[c] == ':') {
                            c++;
                            while (in[c] == ' ' || in[c] == '\t') c++;
                            const char *tp = NULL; size_t tn = 0;
                            ai_trim_slice(in + ps, j - ps, &tp, &tn);
                            if (!fb_putc(out, '(') || !fb_putn(out, tp, tn) ||
                                !fb_putn(out, ")=>", 3)) return 0;
                            i = c; continue;
                        }
                    }
                }
            } else if (strncmp(in + i, "lambda", 6) == 0 &&
                       (in[i + 6] == ' ' || in[i + 6] == '\t' || in[i + 6] == ':')) {
                size_t ps = i + 6, j = ps;
                while (in[j] && in[j] != ':' && in[j] != '"' && in[j] != '\'' &&
                       in[j] != '\n' && in[j] != '{' && in[j] != '[') j++;
                if (in[j] == ':') {
                    const char *tp = NULL; size_t tn = 0;
                    ai_trim_slice(in + ps, j - ps, &tp, &tn);
                    if (tn >= 2 && tp[0] == '(' && tp[tn - 1] == ')') {
                        ai_trim_slice(tp + 1, tn - 2, &tp, &tn);
                    }
                    if (ai_is_valid_param_list(tp, tn)) {
                        size_t c = j + 1;
                        while (in[c] == ' ' || in[c] == '\t') c++;
                        if (!fb_putc(out, '(') || !fb_putn(out, tp, tn) ||
                            !fb_putn(out, ")=>", 3)) return 0;
                        i = c; continue;
                    }
                }
            }
        }
        if (!fb_putc(out, ch)) return 0;
        i++;
    }
    return out->data ? 1 : fb_putn(out, "", 0);
}

static int ai_expand_lambdas_fb(const char *in, FmtBuf *out) {
    char quote = 0;
    for (size_t i = 0; in[i]; ) {
        char ch = in[i];
        if (quote) {
            if (!fb_putc(out, ch)) return 0;
            if (ch == '\\' && in[i + 1]) {
                if (!fb_putc(out, in[i + 1])) return 0;
                i += 2; continue;
            }
            if (ch == quote) quote = 0;
            i++; continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            if (!fb_putc(out, ch)) return 0;
            i++; continue;
        }
        if (ch == '#') {
            while (in[i] && in[i] != '\n') { if (!fb_putc(out, in[i++])) return 0; }
            continue;
        }
        if (ch == '(') {
            int prefix_ok = (i == 0);
            if (!prefix_ok) {
                char prev = in[i - 1];
                prefix_ok = !isalnum((unsigned char)prev) && prev != '_' &&
                            prev != '.' && prev != ')' && prev != ']';
            }
            if (prefix_ok) {
                size_t j = i + 1;
                while (in[j] && in[j] != ')' && in[j] != '(' && in[j] != '"' && in[j] != '\'') j++;
                if (in[j] == ')' && ai_is_valid_param_list(in + i + 1, j - (i + 1))) {
                    size_t k = j + 1;
                    while (in[k] == ' ' || in[k] == '\t') k++;
                    if (in[k] == '=' && in[k + 1] == '>') {
                        k += 2;
                        while (in[k] == ' ' || in[k] == '\t') k++;
                        if (!fb_putn(out, "fn(", 3) ||
                            !fb_putn(out, in + i + 1, j - (i + 1)) ||
                            !fb_putn(out, "): ", 3)) return 0;
                        i = k; continue;
                    }
                }
            }
        }
        if (!fb_putc(out, ch)) return 0;
        i++;
    }
    return out->data ? 1 : fb_putn(out, "", 0);
}

static int ai_compact_expr_fb(const char *in, FmtBuf *out) {
    FmtBuf t1 = {0}, t2 = {0};
    int ok = ai_rewrite_types_fb(in, 1, &t1) &&
             ai_compact_lambdas_fb(t1.data, &t2) &&
             ai_compact_spaces_fb(t2.data, out);
    free(t1.data);
    free(t2.data);
    return ok;
}
