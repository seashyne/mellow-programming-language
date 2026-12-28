/* AI Compact Mode encoder: Human Clean `end` -> `@mai1` compact brace dialect.
 * Produces a token-minimal, indentation-free, 1-to-1 reversible surface form
 * that compiles through the exact same MellowLang compiler, VM, and Cranelift
 * backend. */

static void ai_compact_type_word(const char *in, size_t n, const char **rep, size_t *rlen) {
    static const struct { const char *full; const char *short_t; } kTypes[] = {
        {"int", "i"}, {"float", "f"}, {"str", "s"}, {"bool", "b"},
        {"none", "n"}, {"any", "a"}, {"list", "ls"}, {"map", "mp"},
        {NULL, NULL}
    };
    for (int i = 0; kTypes[i].full; ++i) {
        if (strlen(kTypes[i].full) == n && memcmp(kTypes[i].full, in, n) == 0) {
            *rep = kTypes[i].short_t;
            *rlen = strlen(kTypes[i].short_t);
            return;
        }
    }
    *rep = in;
    *rlen = n;
}

/* True when ':' separates a lambda parameter list from its body expression
 * (e.g. `fn(x): a * x` or `lambda x: i`), rather than annotating a type. */
static int ai_is_lambda_colon(const char *in, size_t colon_pos) {
    size_t k = colon_pos;
    while (k > 0 && (in[k - 1] == ' ' || in[k - 1] == '\t')) k--;
    if (k > 0 && in[k - 1] == ')') {
        int depth = 0;
        size_t j = k;
        while (j > 0) {
            j--;
            if (in[j] == ')') depth++;
            else if (in[j] == '(') { depth--; if (depth == 0) break; }
        }
        if (depth == 0) {
            while (j > 0 && (in[j - 1] == ' ' || in[j - 1] == '\t')) j--;
            size_t we = j;
            while (j > 0 && (isalnum((unsigned char)in[j - 1]) || in[j - 1] == '_')) j--;
            size_t wl = we - j;
            if ((wl == 2 && memcmp(in + j, "fn", 2) == 0) ||
                (wl == 5 && memcmp(in + j, "skill", 5) == 0) ||
                (wl == 8 && memcmp(in + j, "function", 8) == 0)) return 1;
        }
    }
    size_t j = k;
    while (j > 0 && (isalnum((unsigned char)in[j - 1]) || in[j - 1] == '_' ||
                     in[j - 1] == ',' || in[j - 1] == ' ' || in[j - 1] == '\t')) j--;
    while (j < k && (in[j] == ' ' || in[j] == '\t')) j++;
    return (k - j >= 7) && memcmp(in + j, "lambda", 6) == 0 && (in[j + 6] == ' ' || in[j + 6] == '\t');
}

static void ai_compact_types(const char *in, char *out, size_t cap) {
    char quote = 0;
    int map_or_idx = 0;
    size_t w = 0;
    for (size_t i = 0; in[i] && w + 8 < cap; ) {
        char ch = in[i];
        if (quote) {
            out[w++] = ch;
            if (ch == '\\' && in[i + 1]) { out[w++] = in[i + 1]; i += 2; continue; }
            if (ch == quote) quote = 0;
            i++;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; out[w++] = ch; i++; continue; }
        if (ch == '{' || ch == '[') { map_or_idx++; out[w++] = ch; i++; continue; }
        if ((ch == '}' || ch == ']') && map_or_idx > 0) { map_or_idx--; out[w++] = ch; i++; continue; }
        int is_arrow = (ch == '-' && in[i + 1] == '>');
        if (map_or_idx == 0 && (is_arrow || (ch == ':' && !ai_is_lambda_colon(in, i)))) {
            if (is_arrow) {
                while (w > 0 && out[w - 1] == ' ') w--;
                out[w++] = '-'; out[w++] = '>'; i += 2;
            } else {
                out[w++] = ':'; i++;
            }
            size_t ws = i;
            while (in[i] == ' ' || in[i] == '\t') i++;
            if (isalpha((unsigned char)in[i]) || in[i] == '_') {
                size_t ts = i;
                while (isalnum((unsigned char)in[i]) || in[i] == '_') i++;
                size_t tl = i - ts;
                const char *rep = in + ts;
                size_t rlen = tl;
                ai_compact_type_word(in + ts, tl, &rep, &rlen);
                /* Only compact when followed by delimiter/EOL so map/slice stay intact. */
                char next = in[i];
                if (rlen != tl && (next == '\0' || next == ',' || next == ')' ||
                                   next == '=' || next == ' ' || next == '{')) {
                    if (w + rlen + 1 < cap) { memcpy(out + w, rep, rlen); w += rlen; }
                    continue;
                }
                i = ws;
            } else {
                i = ws;
            }
            continue;
        }
        out[w++] = ch;
        i++;
    }
    out[w] = '\0';
}

static void ai_trim_eq_spaces(const char *in, char *out, size_t cap) {
    char quote = 0;
    size_t w = 0;
    for (size_t i = 0; in[i] && w + 2 < cap; ++i) {
        char ch = in[i];
        if (quote) {
            out[w++] = ch;
            if (ch == '\\' && in[i + 1]) { out[w++] = in[i + 1]; i++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; out[w++] = ch; continue; }
        if (ch == ' ' && in[i + 1] == '=') continue;
        if (ch == '=' && w > 0 && out[w - 1] == ' ') w--;
        if (ch == ' ' && w > 0 && (out[w - 1] == '=' || out[w - 1] == ',')) continue;
        out[w++] = ch;
    }
    out[w] = '\0';
}

/* Strip spaces around '=' / ',' and compact type hints on one statement. */
static void ai_compact_expr(const char *in, char *out, size_t cap) {
    char t1[1024];
    ai_compact_types(in, t1, sizeof(t1));
    ai_trim_eq_spaces(t1, out, cap);
}

int mellow_encode_ai_source(const char *human_src, char **out_text, size_t *out_len) {
    if (!human_src || !out_text) return 0;
    char *norm = NULL;
    size_t nlen = 0;
    if (!mellow_format_source(human_src, &norm, &nlen)) return 0;

    FmtBuf out = {0};
    if (!fb_putn(&out, "@mai1\n", 6)) { free(norm); return 0; }

    /* Track block kind: 1=block, 2=match, 3=case, 4=if, 5=try */
    int stack[64];
    int sp = 0;
    int need_semi = 0;
    int bracket_depth = 0;
    const char *p = norm, *start = norm;

    for (;;) {
        if (*p == '\n' || *p == '\0') {
            size_t len = (size_t)(p - start);
            char code_raw[1024], cmt[512];
            int raw_ind = 0, cmt_gap = 1;
            fmt_split_line(start, len, code_raw, sizeof(code_raw), cmt, sizeof(cmt), &raw_ind, &cmt_gap);
            (void)raw_ind; (void)cmt_gap;

            if (!code_raw[0] && !cmt[0]) {
                /* Skip blank lines in compact AI output. */
            } else if (!code_raw[0]) {
                if (out.len > 0 && out.data[out.len - 1] != '\n') {
                    if (!fb_putc(&out, '\n')) goto fail;
                }
                if (!fb_putn(&out, cmt, strlen(cmt)) || !fb_putc(&out, '\n')) goto fail;
                need_semi = 0;
            } else if (bracket_depth > 0) {
                char expr[1024];
                ai_compact_expr(code_raw, expr, sizeof(expr));
                if (!fb_putn(&out, expr, strlen(expr))) goto fail;
                bracket_depth += fmt_bracket_delta(code_raw);
                if (bracket_depth < 0) bracket_depth = 0;
                if (bracket_depth == 0) need_semi = 1;
            } else {
                char body[1024];
                ai_compact_expr(code_raw, body, sizeof(body));
                int delta = fmt_bracket_delta(code_raw);

                if (strcmp(code_raw, "end") == 0) {
                    if (sp > 0 && stack[sp - 1] == 3) {
                        if (!fb_putc(&out, '}')) goto fail;
                        sp--;
                    }
                    if (sp > 0) sp--;
                    if (!fb_putc(&out, '}')) goto fail;
                    if (sp == 0 && !fb_putc(&out, '\n')) goto fail;
                    need_semi = (sp > 0);
                } else if (fmt_word_starts(code_raw, "elif")) {
                    char cbuf[1024]; ai_compact_expr(trim(code_raw + 4), cbuf, sizeof(cbuf));
                    if (!fb_putn(&out, "}|", 2) || !fb_putn(&out, cbuf, strlen(cbuf)) || !fb_putc(&out, '{')) goto fail;
                    need_semi = 0;
                } else if (strcmp(code_raw, "else") == 0) {
                    if (sp > 0 && stack[sp - 1] == 3) { if (!fb_putc(&out, '}')) goto fail; sp--; }
                    if (!fb_putn(&out, "}:{", 3)) goto fail;
                    need_semi = 0;
                } else if (fmt_word_starts(code_raw, "catch")) {
                    char cbuf[256]; ai_compact_expr(trim(code_raw + 5), cbuf, sizeof(cbuf));
                    if (!fb_putn(&out, "}K", 2)) goto fail;
                    if (cbuf[0] && (!fb_putc(&out, ' ') || !fb_putn(&out, cbuf, strlen(cbuf)))) goto fail;
                    if (!fb_putc(&out, '{')) goto fail;
                    need_semi = 0;
                } else if (strcmp(code_raw, "finally") == 0) {
                    if (!fb_putn(&out, "}Z{", 3)) goto fail;
                    need_semi = 0;
                } else if (fmt_word_starts(code_raw, "case")) {
                    if (sp > 0 && stack[sp - 1] == 3) { if (!fb_putc(&out, '}')) goto fail; sp--; }
                    char cbuf[512]; ai_compact_expr(trim(code_raw + 4), cbuf, sizeof(cbuf));
                    if (!fb_putc(&out, '=') || !fb_putn(&out, cbuf, strlen(cbuf)) || !fb_putc(&out, '{')) goto fail;
                    if (sp < 64) stack[sp++] = 3;
                    need_semi = 0;
                } else {
                    if (need_semi && !fb_putc(&out, ';')) goto fail;
                    int opened = 0;
                    if (starts(code_raw, "export function ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 16), h, sizeof(h));
                        if (!fb_putn(&out, "EF ", 3) || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 1;
                    } else if (starts(code_raw, "export fn ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 10), h, sizeof(h));
                        if (!fb_putn(&out, "EF ", 3) || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 1;
                    } else if (starts(code_raw, "function ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 9), h, sizeof(h));
                        if (!fb_putn(&out, "F ", 2) || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 1;
                    } else if (starts(code_raw, "fn ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 3), h, sizeof(h));
                        if (!fb_putn(&out, "F ", 2) || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 1;
                    } else if (starts(code_raw, "struct ")) {
                        char h[512]; ai_compact_expr(trim(code_raw + 7), h, sizeof(h));
                        if (!fb_putn(&out, "S ", 2) || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 1;
                    } else if (starts(code_raw, "enum ")) {
                        char h[512]; ai_compact_expr(trim(code_raw + 5), h, sizeof(h));
                        if (!fb_putn(&out, "E ", 2) || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 1;
                    } else if (starts(code_raw, "if ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 3), h, sizeof(h));
                        if (!fb_putc(&out, '?') || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 4;
                    } else if (starts(code_raw, "for ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 4), h, sizeof(h));
                        if (!fb_putc(&out, '@') || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 1;
                    } else if (starts(code_raw, "while ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 6), h, sizeof(h));
                        if (!fb_putn(&out, "W ", 2) || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 1;
                    } else if (starts(code_raw, "match ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 6), h, sizeof(h));
                        if (!fb_putn(&out, "M ", 2) || !fb_putn(&out, h, strlen(h)) || !fb_putc(&out, '{')) goto fail;
                        opened = 2;
                    } else if (strcmp(code_raw, "try") == 0) {
                        if (!fb_putn(&out, "T{", 2)) goto fail;
                        opened = 5;
                    } else if (starts(code_raw, "let ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 4), h, sizeof(h));
                        if (!fb_putn(&out, "L ", 2) || !fb_putn(&out, h, strlen(h))) goto fail;
                    } else if (starts(code_raw, "const ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 6), h, sizeof(h));
                        if (!fb_putn(&out, "C ", 2) || !fb_putn(&out, h, strlen(h))) goto fail;
                    } else if (strcmp(code_raw, "return") == 0) {
                        if (!fb_putc(&out, 'R')) goto fail;
                    } else if (starts(code_raw, "return ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 7), h, sizeof(h));
                        if (!fb_putn(&out, "R ", 2) || !fb_putn(&out, h, strlen(h))) goto fail;
                    } else if (starts(code_raw, "raise ")) {
                        char h[1024]; ai_compact_expr(trim(code_raw + 6), h, sizeof(h));
                        if (!fb_putn(&out, "! ", 2) || !fb_putn(&out, h, strlen(h))) goto fail;
                    } else if (strcmp(code_raw, "break") == 0) {
                        if (!fb_putc(&out, 'B')) goto fail;
                    } else if (strcmp(code_raw, "continue") == 0) {
                        if (!fb_putc(&out, 'N')) goto fail;
                    } else if (starts(code_raw, "print(")) {
                        char h[1024]; ai_compact_expr(code_raw + 5, h, sizeof(h));
                        if (!fb_putc(&out, 'P') || !fb_putn(&out, h, strlen(h))) goto fail;
                    } else {
                        if (!fb_putn(&out, body, strlen(body))) goto fail;
                    }
                    if (opened) {
                        if (sp < 64) stack[sp++] = opened;
                        need_semi = 0;
                    } else if (delta > 0) {
                        bracket_depth += delta;
                        need_semi = 0;
                    } else {
                        need_semi = 1;
                    }
                }
                if (cmt[0]) {
                    if (!fb_putc(&out, '\n') || !fb_putn(&out, cmt, strlen(cmt)) || !fb_putc(&out, '\n')) goto fail;
                    need_semi = 0;
                }
            }
            if (*p == '\0') break;
            start = ++p;
            continue;
        }
        p++;
    }
    if (out.len > 0 && out.data[out.len - 1] != '\n') {
        if (!fb_putc(&out, '\n')) goto fail;
    }
    free(norm);
    *out_text = out.data;
    if (out_len) *out_len = out.len;
    return 1;
fail:
    free(norm);
    free(out.data);
    return 0;
}
