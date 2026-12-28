/* Canonical Clean `end` source formatter (`mellow fmt`).
 * Normalizes legacy aliases, comment markers (`--`/`//` -> `#`), `~=` -> `!=`,
 * `nil`/`null` -> `none`, strips `then`/`do`/trailing `:` on block headers,
 * inserts missing `end` on Python-style colon-indented blocks, preserves
 * multi-line bracket (`[]`/`{}`/`()`) indentation, and enforces 4-space blocks. */

#include "mellow_fmt_helpers.inc"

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
    if (fmt_word_starts(t, "function") || fmt_word_starts(t, "fn") || fmt_word_starts(t, "export") ||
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
    int sp = 0, blank_run = 0, bracket_depth = 0;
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
            if (bracket_depth == 0) fmt_rewrite_stmt_prefix(code, sizeof(code));

            if (!code[0] && !cmt[0]) {
                if (blank_run == 0 && out.len > 0) { if (!fb_putc(&out, '\n')) goto fail; }
                blank_run++;
            } else if (!code[0]) {
                blank_run = 0;
                if (bracket_depth == 0) {
                    while (sp > 0 && stack[sp - 1].indent_driven && raw_ind <= stack[sp - 1].src_indent) {
                        FmtFrame closed = stack[--sp];
                        if (closed.kind == 3 && sp > 0 && stack[sp - 1].kind == 2 &&
                            stack[sp - 1].indent_driven && raw_ind <= stack[sp - 1].src_indent) continue;
                        if (closed.kind != 3 && !fmt_emit_line(&out, closed.emit_depth, "end", NULL, 1)) goto fail;
                    }
                }
                if (!fmt_emit_line(&out, sp + bracket_depth, cmt, NULL, 1)) goto fail;
            } else if (bracket_depth > 0) {
                blank_run = 0;
                int lead_close = fmt_leading_closes(code);
                int eff_b = bracket_depth - lead_close;
                if (eff_b < 0) eff_b = 0;
                if (!fmt_emit_line(&out, sp + eff_b, code, cmt, cmt_gap)) goto fail;
                bracket_depth += fmt_bracket_delta(code);
                if (bracket_depth < 0) bracket_depth = 0;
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
                        int delta = fmt_bracket_delta(code);
                        if (!fmt_emit_line(&out, sp, (hk > 0 || had_colon) ? bare : code, cmt, cmt_gap)) goto fail;
                        if (delta > 0) {
                            bracket_depth += delta;
                        } else if (hk > 0 && !has_inline_colon && !fmt_word_ends(bare, "end") && sp < 64) {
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
    int write_in_place = 0, check_only = 0, mode = 0; /* 0=human, 1=to-ai, 2=to-human */
    const char *path = NULL;
    for (int i = 2; i < argc; ++i) {
        if (!strcmp(argv[i], "--write") || !strcmp(argv[i], "-w")) write_in_place = 1;
        else if (!strcmp(argv[i], "--check")) check_only = 1;
        else if (!strcmp(argv[i], "--to-ai") || !strcmp(argv[i], "--ai")) mode = 1;
        else if (!strcmp(argv[i], "--to-human") || !strcmp(argv[i], "--human")) mode = 2;
        else if (!path) path = argv[i];
        else { fprintf(stderr, "usage: %s fmt [--write|-w|--check] [--to-ai|--to-human] <file>\n", argv[0]); return 1; }
    }
    if (!path) { fprintf(stderr, "usage: %s fmt [--write|-w|--check] [--to-ai|--to-human] <file>\n", argv[0]); return 1; }
    char *src = read_text_file(path);
    if (!src) { fprintf(stderr, "cannot open %s\n", path); return 1; }
    char *formatted = NULL;
    size_t flen = 0;
    int ok = 0;
    if (mode == 1) {
        if (mellow_is_ai_source(src, path)) ok = mellow_decode_ai_source(src, &formatted, &flen) && (formatted ? 1 : 0);
        if (ok) {
            char *tmp = formatted; formatted = NULL; flen = 0;
            ok = mellow_encode_ai_source(tmp, &formatted, &flen);
            free(tmp);
        } else {
            ok = mellow_encode_ai_source(src, &formatted, &flen);
        }
    } else if (mode == 2 || mellow_is_ai_source(src, path)) {
        ok = mellow_decode_ai_source(src, &formatted, &flen);
    } else {
        ok = mellow_format_source(src, &formatted, &flen);
    }
    if (!ok) {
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
