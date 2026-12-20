/* Canonical Clean `end` source formatter (`mellow fmt`).
 * Normalizes legacy aliases, comment markers (`--`/`//` -> `#`), `~=` -> `!=`,
 * `nil`/`null` -> `none`, strips `then`/`do`/trailing `:` on block headers,
 * inserts missing `end` on Python-style colon-indented blocks, and re-indents
 * every block strictly with 4 spaces per level. */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} FmtBuf;

static int fb_reserve(FmtBuf *b, size_t extra) {
    if (b->len + extra + 1 <= b->cap) return 1;
    size_t next = b->cap ? b->cap * 2 : 1024;
    while (next < b->len + extra + 1) next *= 2;
    char *p = (char *)realloc(b->data, next);
    if (!p) return 0;
    b->data = p;
    b->cap = next;
    return 1;
}

static int fb_putn(FmtBuf *b, const char *s, size_t n) {
    if (!fb_reserve(b, n)) return 0;
    if (n) memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 1;
}

static int fb_putc(FmtBuf *b, char ch) {
    return fb_putn(b, &ch, 1);
}

static int fb_put_indent(FmtBuf *b, int depth) {
    int spaces = depth * 4;
    if (!fb_reserve(b, (size_t)spaces)) return 0;
    if (spaces > 0) memset(b->data + b->len, ' ', (size_t)spaces);
    b->len += (size_t)spaces;
    b->data[b->len] = '\0';
    return 1;
}

static int fmt_is_ident(unsigned char ch) {
    return isalnum(ch) || ch == '_';
}

static int fmt_word_starts(const char *s, const char *kw) {
    size_t n = strlen(kw);
    return strncmp(s, kw, n) == 0 && (s[n] == '\0' || isspace((unsigned char)s[n]));
}

static int fmt_word_ends(const char *s, const char *kw) {
    size_t slen = strlen(s), n = strlen(kw);
    if (slen < n || strcmp(s + slen - n, kw) != 0) return 0;
    return slen == n || isspace((unsigned char)s[slen - n - 1]);
}

/* Split raw line into trimmed code + optional comment (rewriting `--`/`//` to `#`). */
static void fmt_split_line(const char *raw, size_t len, char *code, size_t code_cap,
                           char *comment, size_t cmt_cap, int *raw_indent, int *cmt_gap) {
    size_t i = 0;
    int ind = 0;
    while (i < len && (raw[i] == ' ' || raw[i] == '\t')) {
        ind += (raw[i] == '\t') ? 4 : 1;
        i++;
    }
    *raw_indent = ind;
    *cmt_gap = 1;
    comment[0] = '\0';

    char quote = 0;
    int depth = 0;
    size_t code_end = len, cmt_start = len;
    int cmt_skip = 0;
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
    if (cmt_start < len && ce > i) {
        int gap = (int)(cmt_start - ce);
        *cmt_gap = gap > 2 ? 2 : (gap < 1 ? 1 : gap);
    }
    size_t clen = ce > i ? ce - i : 0;
    if (clen >= code_cap) clen = code_cap - 1;
    if (clen) memcpy(code, raw + i, clen);
    code[clen] = '\0';

    if (cmt_start < len) {
        size_t rest_s = cmt_start + (size_t)cmt_skip;
        size_t rest_e = len;
        while (rest_e > rest_s && isspace((unsigned char)raw[rest_e - 1])) rest_e--;
        size_t w = 0;
        if (cmt_cap > 2) {
            comment[w++] = '#';
            if (cmt_skip == 2 && rest_s < rest_e && raw[rest_s] != ' ' && raw[rest_s] != '\t')
                comment[w++] = ' ';
            size_t copy_n = rest_e - rest_s;
            if (copy_n >= cmt_cap - w) copy_n = cmt_cap - w - 1;
            if (copy_n) memcpy(comment + w, raw + rest_s, copy_n);
            w += copy_n;
        }
        comment[w] = '\0';
    }
}

/* Rewrite `~=`, `nil`, `null` outside string literals into canonical forms. */
static void fmt_rewrite_expr_tokens(const char *in, char *out, size_t cap) {
    char quote = 0;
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
        if (ch == '~' && in[i + 1] == '=') { out[w++] = '!'; out[w++] = '='; i += 2; continue; }
        int ok_l = (i == 0) || (!fmt_is_ident((unsigned char)in[i - 1]) && in[i - 1] != '.');
        if (ok_l && strncmp(in + i, "nil", 3) == 0 && !fmt_is_ident((unsigned char)in[i + 3])) {
            memcpy(out + w, "none", 4); w += 4; i += 3; continue;
        }
        if (ok_l && strncmp(in + i, "null", 4) == 0 && !fmt_is_ident((unsigned char)in[i + 4])) {
            memcpy(out + w, "none", 4); w += 4; i += 4; continue;
        }
        out[w++] = ch;
        i++;
    }
    out[w] = '\0';
}

static void fmt_rewrite_stmt_prefix(char *buf, size_t cap) {
    static const struct { const char *from; const char *to; } map[] = {
        {"export def ", "export fn "}, {"local ", "let "}, {"var ", "let "},
        {"keep ", "let "}, {"def ", "fn "}, {"function ", "fn "},
        {"skill ", "fn "}, {"check ", "if "}, {"also ", "elif "},
        {"elseif ", "elif "}, {"throw ", "raise "}
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i) {
        size_t fl = strlen(map[i].from), tl = strlen(map[i].to);
        if (strncmp(buf, map[i].from, fl) == 0) {
            size_t rem = strlen(buf + fl);
            if (tl + rem + 1 <= cap) {
                memmove(buf + tl, buf + fl, rem + 1);
                memcpy(buf, map[i].to, tl);
            }
            return;
        }
    }
    if (starts(buf, "show ")) {
        char tmp[1024];
        const char *arg = trim(buf + 5);
        snprintf(tmp, sizeof(tmp), "print(%s)", arg);
        snprintf(buf, cap, "%s", tmp);
    }
}

typedef struct {
    int kind;          /* 1=block, 2=match, 3=case, 4=if, 5=try */
    int emit_depth;
    int src_indent;
    int indent_driven;
} FmtFrame;

static int fmt_header_kind(const char *t) {
    if (fmt_word_starts(t, "match")) return 2;
    if (fmt_word_starts(t, "if")) return 4;
    if (strcmp(t, "try") == 0) return 5;
    if (fmt_word_starts(t, "fn") || fmt_word_starts(t, "export") ||
        fmt_word_starts(t, "struct") || fmt_word_starts(t, "enum") ||
        fmt_word_starts(t, "for") || fmt_word_starts(t, "while")) return 1;
    return 0;
}

static int fmt_is_cont(const char *t, int top_kind) {
    if (top_kind == 4 && (fmt_word_starts(t, "elif") || strcmp(t, "else") == 0)) return 1;
    if (top_kind == 5 && (fmt_word_starts(t, "catch") || strcmp(t, "finally") == 0)) return 1;
    if ((top_kind == 2 || top_kind == 3) && (fmt_word_starts(t, "case") || strcmp(t, "else") == 0)) return 1;
    return 0;
}

static int fmt_emit_line(FmtBuf *out, int depth, const char *code, const char *cmt, int gap) {
    if (!fb_put_indent(out, depth) || !fb_putn(out, code, strlen(code))) return 0;
    if (cmt && cmt[0]) {
        for (int g = 0; g < gap; ++g) if (!fb_putc(out, ' ')) return 0;
        if (!fb_putn(out, cmt, strlen(cmt))) return 0;
    }
    return fb_putc(out, '\n');
}

int mellow_format_source(const char *source, char **out_text, size_t *out_len) {
    FmtBuf out = {0};
    FmtFrame stack[64];
    int sp = 0, blank_run = 0;
    const char *p = source, *start = source;
    if (!source || !out_text) return 0;

    for (;;) {
        if (*p == '\n' || *p == '\0') {
            size_t len = (size_t)(p - start);
            if (len > 0 && start[len - 1] == '\r') len--;
            char code_raw[1024], code[1024], cmt[512];
            int raw_ind = 0, cmt_gap = 1;
            fmt_split_line(start, len, code_raw, sizeof(code_raw), cmt, sizeof(cmt), &raw_ind, &cmt_gap);
            fmt_rewrite_expr_tokens(code_raw, code, sizeof(code));
            fmt_rewrite_stmt_prefix(code, sizeof(code));

            if (!code[0] && !cmt[0]) {
                if (blank_run == 0 && out.len > 0) { if (!fb_putc(&out, '\n')) goto fail; }
                blank_run++;
            } else if (!code[0]) {
                blank_run = 0;
                while (sp > 0 && stack[sp - 1].indent_driven && raw_ind <= stack[sp - 1].src_indent) {
                    FmtFrame closed = stack[--sp];
                    if (closed.kind == 3 && sp > 0 && stack[sp - 1].kind == 2 &&
                        stack[sp - 1].indent_driven && raw_ind <= stack[sp - 1].src_indent) continue;
                    if (closed.kind != 3 && !fmt_emit_line(&out, closed.emit_depth, "end", NULL, 1)) goto fail;
                }
                if (!fmt_emit_line(&out, sp, cmt, NULL, 1)) goto fail;
            } else {
                blank_run = 0;
                size_t clen = strlen(code);
                int had_colon = (clen > 0 && code[clen - 1] == ':');
                char bare[1024];
                snprintf(bare, sizeof(bare), "%s", code);
                if (had_colon && (fmt_header_kind(bare) || fmt_word_starts(bare, "elif") ||
                    strcmp(bare, "else:") == 0 || fmt_word_starts(bare, "catch") ||
                    strcmp(bare, "finally:") == 0 || fmt_word_starts(bare, "case"))) {
                    bare[--clen] = '\0';
                    while (clen > 0 && isspace((unsigned char)bare[clen - 1])) bare[--clen] = '\0';
                }
                if ((fmt_word_starts(bare, "if") || fmt_word_starts(bare, "elif")) && fmt_word_ends(bare, "then")) {
                    clen -= 4;
                    while (clen > 0 && isspace((unsigned char)bare[clen - 1])) clen--;
                    bare[clen] = '\0';
                } else if ((fmt_word_starts(bare, "for") || fmt_word_starts(bare, "while")) && fmt_word_ends(bare, "do")) {
                    clen -= 2;
                    while (clen > 0 && isspace((unsigned char)bare[clen - 1])) clen--;
                    bare[clen] = '\0';
                }

                if (strcmp(bare, "end") == 0) {
                    if (sp > 0 && stack[sp - 1].kind == 3) sp--;
                    int ed = (sp > 0) ? stack[--sp].emit_depth : 0;
                    if (!fmt_emit_line(&out, ed, "end", cmt, cmt_gap)) goto fail;
                } else {
                    while (sp > 0 && stack[sp - 1].indent_driven && raw_ind <= stack[sp - 1].src_indent) {
                        if (raw_ind == stack[sp - 1].src_indent && fmt_is_cont(bare, stack[sp - 1].kind)) break;
                        FmtFrame closed = stack[--sp];
                        if (closed.kind != 3) {
                            if (!fmt_emit_line(&out, closed.emit_depth, "end", NULL, 1)) goto fail;
                        }
                    }
                    int top_k = sp > 0 ? stack[sp - 1].kind : 0;
                    if (sp > 0 && fmt_is_cont(bare, top_k)) {
                        if (top_k == 3) sp--;
                        int ed = (sp > 0) ? stack[sp - 1].emit_depth : 0;
                        int parent_ind = (sp > 0) ? stack[sp - 1].indent_driven : had_colon;
                        if (fmt_word_starts(bare, "case") || (sp > 0 && stack[sp - 1].kind == 2 && strcmp(bare, "else") == 0)) {
                            int ce = ed + 1;
                            if (!fmt_emit_line(&out, ce, bare, cmt, cmt_gap)) goto fail;
                            if (sp < 64) stack[sp++] = (FmtFrame){3, ce, raw_ind, parent_ind};
                        } else {
                            if (!fmt_emit_line(&out, ed, bare, cmt, cmt_gap)) goto fail;
                        }
                    } else {
                        int hk = fmt_header_kind(bare);
                        int has_inline_colon = (!had_colon && hk > 0 && lb_has_top_colon(bare));
                        if (!fmt_emit_line(&out, sp, (hk > 0 || had_colon) ? bare : code, cmt, cmt_gap)) goto fail;
                        if (hk > 0 && !has_inline_colon && !fmt_word_ends(bare, "end") && sp < 64) {
                            int cur_depth = sp;
                            stack[sp++] = (FmtFrame){hk, cur_depth, raw_ind, had_colon};
                        }
                    }
                }
            }
            if (*p == '\0') break;
            start = ++p;
            continue;
        }
        p++;
    }
    while (sp > 0 && stack[sp - 1].indent_driven) {
        FmtFrame closed = stack[--sp];
        if (closed.kind != 3) {
            if (!fmt_emit_line(&out, closed.emit_depth, "end", NULL, 1)) goto fail;
        }
    }
    while (out.len > 1 && out.data[out.len - 1] == '\n' && out.data[out.len - 2] == '\n') {
        out.data[--out.len] = '\0';
    }
    *out_text = out.data ? out.data : copy_text("", 0);
    if (out_len) *out_len = out.len;
    return 1;
fail:
    free(out.data);
    return 0;
}

int mellow_fmt_cli(int argc, char **argv) {
    int write_in_place = 0, check_only = 0;
    const char *path = NULL;
    for (int i = 2; i < argc; ++i) {
        if (!strcmp(argv[i], "--write") || !strcmp(argv[i], "-w")) write_in_place = 1;
        else if (!strcmp(argv[i], "--check")) check_only = 1;
        else if (!path) path = argv[i];
        else { fprintf(stderr, "usage: %s fmt [--write|-w|--check] <file>\n", argv[0]); return 1; }
    }
    if (!path) { fprintf(stderr, "usage: %s fmt [--write|-w|--check] <file>\n", argv[0]); return 1; }
    char *src = read_text_file(path);
    if (!src) { fprintf(stderr, "cannot open %s\n", path); return 1; }
    char *formatted = NULL;
    size_t flen = 0;
    if (!mellow_format_source(src, &formatted, &flen)) {
        free(src);
        fprintf(stderr, "failed to format %s\n", path);
        return 1;
    }
    int same = (strcmp(src, formatted) == 0);
    free(src);
    if (check_only) {
        free(formatted);
        if (!same) { fprintf(stderr, "%s: needs formatting\n", path); return 1; }
        printf("OK %s (formatted)\n", path);
        return 0;
    }
    if (write_in_place) {
        if (!same) {
            FILE *f = fopen(path, "wb");
            if (!f || fwrite(formatted, 1, flen, f) != flen || fclose(f) != 0) {
                free(formatted);
                fprintf(stderr, "failed to write %s\n", path);
                return 1;
            }
        }
        free(formatted);
        printf("Formatted %s\n", path);
        return 0;
    }
    if (flen) fwrite(formatted, 1, flen, stdout);
    free(formatted);
    return 0;
}
