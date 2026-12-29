/* AI Compact Mode encoder: Human Clean `end` -> `@mai1` compact brace dialect.
 * Uses dynamic `FmtBuf` throughout so long statements, maps, and lists are
 * never silently truncated. */

static int ai_emit_prefixed(FmtBuf *out, const char *prefix, const char *rest, const char *suffix) {
    FmtBuf h = {0};
    const char *ts = NULL;
    size_t tn = 0;
    ai_trim_slice(rest, strlen(rest), &ts, &tn);
    char *copy = copy_text(ts, tn);
    if (!copy) return 0;
    int ok = ai_compact_expr_fb(copy, &h) &&
             fb_puts(out, prefix) &&
             fb_putn(out, h.data, h.len) &&
             (!suffix || fb_puts(out, suffix));
    free(copy);
    free(h.data);
    return ok;
}

static int ai_encode_stmt_line(FmtBuf *out, const char *code_raw, int *stack, int *sp,
                               int *need_semi, int *bracket_depth) {
    if (strcmp(code_raw, "end") == 0) {
        if (*sp > 0 && stack[*sp - 1] == 3) {
            if (!fb_putc(out, '}')) return 0;
            (*sp)--;
        }
        if (*sp > 0) (*sp)--;
        if (!fb_putc(out, '}')) return 0;
        if (*sp == 0 && !fb_putc(out, '\n')) return 0;
        *need_semi = (*sp > 0);
        return 1;
    }
    if (fmt_word_starts(code_raw, "elif")) {
        *need_semi = 0;
        return ai_emit_prefixed(out, "}|", code_raw + 4, "{");
    }
    if (strcmp(code_raw, "else") == 0) {
        if (*sp > 0 && stack[*sp - 1] == 3) {
            if (!fb_putc(out, '}')) return 0;
            (*sp)--;
        }
        *need_semi = 0;
        return fb_putn(out, "}:{", 3);
    }
    if (fmt_word_starts(code_raw, "catch")) {
        const char *ts = NULL; size_t tn = 0;
        ai_trim_slice(code_raw + 5, strlen(code_raw + 5), &ts, &tn);
        *need_semi = 0;
        if (!tn) return fb_putn(out, "}K{", 3);
        return ai_emit_prefixed(out, "}K ", ts, "{");
    }
    if (strcmp(code_raw, "finally") == 0) {
        *need_semi = 0;
        return fb_putn(out, "}Z{", 3);
    }
    if (fmt_word_starts(code_raw, "case")) {
        if (*sp > 0 && stack[*sp - 1] == 3) {
            if (!fb_putc(out, '}')) return 0;
            (*sp)--;
        }
        if (!ai_emit_prefixed(out, "=", code_raw + 4, "{")) return 0;
        if (*sp < 64) stack[(*sp)++] = 3;
        *need_semi = 0;
        return 1;
    }

    if (*need_semi && !fb_putc(out, ';')) return 0;
    int opened = 0, ok = 1;
    if (starts(code_raw, "export function ")) {
        ok = ai_emit_prefixed(out, "EF ", code_raw + 16, "{"); opened = 1;
    } else if (starts(code_raw, "export fn ")) {
        ok = ai_emit_prefixed(out, "EF ", code_raw + 10, "{"); opened = 1;
    } else if (starts(code_raw, "function ")) {
        ok = ai_emit_prefixed(out, "F ", code_raw + 9, "{"); opened = 1;
    } else if (starts(code_raw, "fn ")) {
        ok = ai_emit_prefixed(out, "F ", code_raw + 3, "{"); opened = 1;
    } else if (starts(code_raw, "struct ")) {
        ok = ai_emit_prefixed(out, "S ", code_raw + 7, "{"); opened = 1;
    } else if (starts(code_raw, "enum ")) {
        ok = ai_emit_prefixed(out, "E ", code_raw + 5, "{"); opened = 1;
    } else if (starts(code_raw, "if ")) {
        ok = ai_emit_prefixed(out, "?", code_raw + 3, "{"); opened = 4;
    } else if (starts(code_raw, "for ")) {
        ok = ai_emit_prefixed(out, "@", code_raw + 4, "{"); opened = 1;
    } else if (starts(code_raw, "while ")) {
        ok = ai_emit_prefixed(out, "W ", code_raw + 6, "{"); opened = 1;
    } else if (starts(code_raw, "match ")) {
        ok = ai_emit_prefixed(out, "M ", code_raw + 6, "{"); opened = 2;
    } else if (strcmp(code_raw, "try") == 0) {
        ok = fb_putn(out, "T{", 2); opened = 5;
    } else if (starts(code_raw, "let ")) {
        ok = ai_emit_prefixed(out, "L ", code_raw + 4, NULL);
    } else if (starts(code_raw, "const ")) {
        ok = ai_emit_prefixed(out, "C ", code_raw + 6, NULL);
    } else if (strcmp(code_raw, "return") == 0) {
        ok = fb_putc(out, 'R');
    } else if (starts(code_raw, "return ")) {
        ok = ai_emit_prefixed(out, "R ", code_raw + 7, NULL);
    } else if (starts(code_raw, "raise ")) {
        ok = ai_emit_prefixed(out, "! ", code_raw + 6, NULL);
    } else if (strcmp(code_raw, "break") == 0) {
        ok = fb_putc(out, 'B');
    } else if (strcmp(code_raw, "continue") == 0) {
        ok = fb_putc(out, 'N');
    } else if (starts(code_raw, "import ") || starts(code_raw, "use ") || starts(code_raw, "need ")) {
        const char *rest = starts(code_raw, "import ") ? code_raw + 7 :
                           starts(code_raw, "use ") ? code_raw + 4 : code_raw + 5;
        const char *ts = NULL; size_t tn = 0;
        ai_trim_slice(rest, strlen(rest), &ts, &tn);
        if (ai_has_top_as(ts, tn)) {
            ok = fb_putn(out, "I ", 2) && fb_putn(out, ts, tn);
        } else {
            ok = fb_puts(out, code_raw);
        }
    } else if (starts(code_raw, "print(")) {
        ok = ai_emit_prefixed(out, "P", code_raw + 5, NULL);
    } else {
        FmtBuf body = {0};
        ok = ai_compact_expr_fb(code_raw, &body) && fb_putn(out, body.data, body.len);
        free(body.data);
    }
    if (!ok) return 0;
    if (opened) {
        if (*sp < 64) stack[(*sp)++] = opened;
        *need_semi = 0;
    } else {
        int delta = fmt_bracket_delta(code_raw);
        if (delta > 0) { *bracket_depth += delta; *need_semi = 0; }
        else *need_semi = 1;
    }
    return 1;
}

static int ai_flush_pending_fn(PendingFn *pf, FmtBuf *out, int *stack, int *sp, int *need_semi) {
    if (pf->state == 0) return 1;
    if (*need_semi && !fb_putc(out, ';')) return 0;
    if (!ai_emit_prefixed(out, pf->is_exp ? "EF " : "F ", pf->hdr.data, "{")) return 0;
    if (*sp < 64) stack[(*sp)++] = 1;
    *need_semi = 0;
    if (pf->state == 2) {
        if (!ai_emit_prefixed(out, "R ", pf->ret_expr.data, NULL)) return 0;
        *need_semi = 1;
        if (pf->ret_cmt.len > 0 && !ai_emit_inline_cmt(out, pf->ret_cmt.data, need_semi)) return 0;
    }
    ai_pending_reset(pf);
    return 1;
}

static int ai_emit_folded_fn(PendingFn *pf, FmtBuf *out, int sp, int *need_semi) {
    FmtBuf body = {0};
    int ok = (!*need_semi || fb_putc(out, ';')) &&
             ai_emit_prefixed(out, pf->is_exp ? "EF " : "F ", pf->hdr.data, "=>") &&
             ai_compact_expr_fb(pf->ret_expr.data, &body) &&
             fb_putn(out, body.data, body.len);
    free(body.data);
    if (!ok) return 0;
    if (pf->ret_cmt.len > 0) {
        if (!fb_putc(out, ' ') || !fb_putn(out, pf->ret_cmt.data, pf->ret_cmt.len) || !fb_putc(out, '\n')) return 0;
        *need_semi = 0;
    } else if (sp > 0) {
        *need_semi = 1;
    } else {
        if (!fb_putc(out, '\n')) return 0;
        *need_semi = 0;
    }
    ai_pending_reset(pf);
    return 1;
}

int mellow_encode_ai_source(const char *human_src, char **out_text, size_t *out_len) {
    if (!human_src || !out_text) return 0;
    char *norm = NULL;
    size_t nlen = 0;
    int owns_norm = 0;
    if (!ai_has_long_line(human_src, 900)) {
        if (!mellow_format_source(human_src, &norm, &nlen)) return 0;
        owns_norm = 1;
    } else {
        norm = (char *)human_src;
    }

    FmtBuf out = {0};
    PendingFn pf = {0};
    int stack[64];
    int sp = 0, need_semi = 0, bracket_depth = 0;
    const char *p = norm, *start = norm;
    if (!fb_putn(&out, "@mai1\n", 6)) goto fail;

    for (;;) {
        if (*p == '\n' || *p == '\0') {
            FmtBuf code = {0}, cmt = {0};
            if (!ai_split_line_dyn(start, (size_t)(p - start), &code, &cmt)) {
                free(code.data); free(cmt.data); goto fail;
            }
            if (!code.data[0] && !cmt.data[0]) {
                /* Skip blank lines in compact AI output. */
            } else if (!code.data[0]) {
                if (!ai_flush_pending_fn(&pf, &out, stack, &sp, &need_semi)) {
                    free(code.data); free(cmt.data); goto fail;
                }
                if (out.len > 0 && out.data[out.len - 1] != '\n' && !fb_putc(&out, '\n')) {
                    free(code.data); free(cmt.data); goto fail;
                }
                if (!fb_putn(&out, cmt.data, cmt.len) || !fb_putc(&out, '\n')) {
                    free(code.data); free(cmt.data); goto fail;
                }
                need_semi = 0;
            } else if (bracket_depth > 0) {
                FmtBuf expr = {0};
                int ok = ai_compact_expr_fb(code.data, &expr) && fb_putn(&out, expr.data, expr.len);
                free(expr.data);
                if (!ok) { free(code.data); free(cmt.data); goto fail; }
                bracket_depth += fmt_bracket_delta(code.data);
                if (bracket_depth < 0) bracket_depth = 0;
                if (cmt.data[0]) {
                    if (!ai_emit_inline_cmt(&out, cmt.data, &need_semi)) {
                        free(code.data); free(cmt.data); goto fail;
                    }
                } else if (bracket_depth == 0) {
                    need_semi = 1;
                }
            } else {
                int handled = 0;
                if (pf.state == 1 && starts(code.data, "return ") && fmt_bracket_delta(code.data) == 0) {
                    const char *rs = NULL; size_t rn = 0;
                    ai_trim_slice(code.data + 7, strlen(code.data + 7), &rs, &rn);
                    if (rn > 0) {
                        if (!fb_putn(&pf.ret_expr, rs, rn) ||
                            (cmt.data[0] && !fb_putn(&pf.ret_cmt, cmt.data, cmt.len))) {
                            free(code.data); free(cmt.data); goto fail;
                        }
                        pf.state = 2;
                        handled = 1;
                    }
                } else if (pf.state == 2 && strcmp(code.data, "end") == 0 && !cmt.data[0]) {
                    if (!ai_emit_folded_fn(&pf, &out, sp, &need_semi)) {
                        free(code.data); free(cmt.data); goto fail;
                    }
                    handled = 1;
                }
                if (!handled) {
                    int is_exp = 0; const char *hdr = NULL;
                    if (!ai_flush_pending_fn(&pf, &out, stack, &sp, &need_semi)) {
                        free(code.data); free(cmt.data); goto fail;
                    }
                    if (!cmt.data[0] && fmt_bracket_delta(code.data) == 0 &&
                        ai_match_fn_header(code.data, &is_exp, &hdr)) {
                        pf.is_exp = is_exp;
                        if (!fb_puts(&pf.hdr, hdr)) {
                            free(code.data); free(cmt.data); goto fail;
                        }
                        pf.state = 1;
                    } else {
                        if (!ai_encode_stmt_line(&out, code.data, stack, &sp, &need_semi, &bracket_depth) ||
                            !ai_emit_inline_cmt(&out, cmt.data, &need_semi)) {
                            free(code.data); free(cmt.data); goto fail;
                        }
                    }
                }
            }
            free(code.data);
            free(cmt.data);
            if (*p == '\0') break;
            start = ++p;
            continue;
        }
        p++;
    }
    if (!ai_flush_pending_fn(&pf, &out, stack, &sp, &need_semi)) goto fail;
    if (out.len > 0 && out.data[out.len - 1] != '\n' && !fb_putc(&out, '\n')) goto fail;
    ai_pending_free(&pf);
    if (owns_norm) free(norm);
    *out_text = out.data;
    if (out_len) *out_len = out.len;
    return 1;
fail:
    ai_pending_free(&pf);
    if (owns_norm) free(norm);
    free(out.data);
    return 0;
}
