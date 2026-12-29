/* Postfix chaining (`.field`, `.method(...)`, `[idx]`, `[a:b]`) and multi-dot
 * struct path resolution (`a.b.c`, `a.b.method(...)`). Included by mellowc_parser.c. */

static int chain_struct_from_type(Compiler *c, const char *tname) {
    if (!tname || !*tname) return -1;
    return find_struct(c, tname, strlen(tname));
}

static int chain_emit_field_access(Compiler *c, int sid, const char *fname, size_t flen, int *out_sid) {
    if (sid < 0 || sid >= c->struct_count) {
        set_error(c, "cannot access field on non-struct expression");
        return 0;
    }
    int fidx = struct_field_index(&c->structs[sid], fname, flen);
    if (fidx < 0) {
        set_error(c, "unknown struct field");
        return 0;
    }
    int ci = add_const(c, mval_i64((int64_t)fidx));
    if (ci < 0 || emit(c, MOP_PUSH_CONST, ci, 0, 0) < 0 || emit(c, MOP_GETITEM, 0, 0, 0) < 0)
        return 0;
    *out_sid = chain_struct_from_type(c, c->structs[sid].field_types[fidx]);
    return 1;
}

static int chain_emit_method_call(Expr *e, int sid, int cur_type, const char *mname, size_t mlen,
                                  int *out_sid, int *out_type) {
    Compiler *c = e->compiler;
    if (sid < 0 || sid >= c->struct_count) {
        int hof_k = lookup_hof_kind(mname, mlen);
        if (hof_k != MHOF_NONE) {
            if (!emit_hof_method(e, hof_k, 1, out_type)) return 0;
            *out_sid = -1;
            return 1;
        }
        int ret_type = MTYPE_UNKNOWN, min_a = 0, max_a = 0, is_mut = 0;
        int sys_id = lookup_builtin_method(cur_type, mname, mlen, &ret_type, &min_a, &max_a, &is_mut);
        if (!sys_id) {
            set_error_expr(e, "unknown method on value");
            return 0;
        }
        (void)is_mut;
        if (!emit_builtin_method_call_args(e, sys_id, min_a, max_a)) return 0;
        *out_sid = -1;
        *out_type = ret_type;
        return 1;
    }
    char full[128];
    snprintf(full, sizeof(full), "%s__%.*s", c->structs[sid].name, (int)mlen, mname);
    Function *mfn = find_function(c, full, strlen(full));
    if (!mfn) {
        set_error_expr(e, "unknown struct method");
        return 0;
    }
    int argc = 1; /* receiver `self` is already on top of stack */
    lex_next(&e->lexer); /* consume '(' */
    while (e->lexer.token.kind != TK_RP && e->lexer.token.kind != TK_EOF) {
        if (!parse_expression(e, 0)) return 0;
        argc++;
        if (e->lexer.token.kind != TK_COMMA) break;
        lex_next(&e->lexer);
        if (e->lexer.token.kind == TK_RP) break;
    }
    if (!expect(e, TK_RP, "expected ')' after method arguments")) return 0;
    if (emit(c, MOP_PUSH_CONST, mfn->const_slot, 0, 0) < 0 ||
        emit(c, MOP_CALL, argc, 0, 0) < 0) return 0;
    *out_sid = chain_struct_from_type(c, mfn->ret_type);
    *out_type = method_type_from_name(mfn->ret_type);
    return 1;
}

static int parse_postfix_chain(Expr *e, int cur_sid, int cur_type) {
    Compiler *c = e->compiler;
    for (;;) {
        if (e->lexer.token.kind == TK_LP) {
            int argc = 0;
            lex_next(&e->lexer);
            while (e->lexer.token.kind != TK_RP && e->lexer.token.kind != TK_EOF) {
                if (!parse_expression(e, 0)) return 0;
                argc++;
                if (e->lexer.token.kind != TK_COMMA) break;
                lex_next(&e->lexer);
                if (e->lexer.token.kind == TK_RP) break;
            }
            if (!expect(e, TK_RP, "expected ')' after arguments")) return 0;
            if (emit(c, MOP_CALL_VAL, argc, 0, 0) < 0) return 0;
            cur_sid = -1;
            cur_type = MTYPE_UNKNOWN;
            continue;
        }
        if (e->lexer.token.kind == TK_LB) {
            int have_start = 0, have_stop = 0;
            lex_next(&e->lexer);
            if (e->lexer.token.kind != TK_COLON) {
                if (!parse_expression(e, 0)) return 0;
                have_start = 1;
            }
            if (e->lexer.token.kind == TK_COLON) {
                lex_next(&e->lexer);
                if (!have_start) {
                    int zero = add_const(c, mval_i64(0));
                    if (zero < 0 || emit(c, MOP_PUSH_CONST, zero, 0, 0) < 0) return 0;
                }
                if (e->lexer.token.kind != TK_RB) {
                    if (!parse_expression(e, 0)) return 0;
                    have_stop = 1;
                }
                if (e->lexer.token.kind == TK_COLON) {
                    set_error_expr(e, "slice step is not supported by the native runtime");
                    return 0;
                }
                if (!expect(e, TK_RB, "expected ']' after slice")) return 0;
                if (emit(c, MOP_SYSCALL, 230, have_stop ? 3 : 2, 1) < 0) return 0;
            } else {
                if (!expect(e, TK_RB, "expected ']' after index")) return 0;
                if (emit(c, MOP_GETITEM, 0, 0, 0) < 0) return 0;
                cur_type = MTYPE_UNKNOWN;
            }
            cur_sid = -1;
            continue;
        }
        if (e->lexer.token.kind == TK_DOT) {
            lex_next(&e->lexer);
            if (e->lexer.token.kind != TK_ID) {
                set_error_expr(e, "expected field or method name after '.'");
                return 0;
            }
            Token mem = e->lexer.token;
            lex_next(&e->lexer);
            const char *p = mem.start;
            size_t rem = mem.len;
            while (rem > 0) {
                const char *dot = memchr(p, '.', rem);
                size_t seg = dot ? (size_t)(dot - p) : rem;
                int is_last = (dot == NULL);
                if (is_last && e->lexer.token.kind == TK_LP) {
                    if (!chain_emit_method_call(e, cur_sid, cur_type, p, seg, &cur_sid, &cur_type)) return 0;
                } else {
                    if (!chain_emit_field_access(c, cur_sid, p, seg, &cur_sid)) return 0;
                    cur_type = MTYPE_UNKNOWN;
                }
                if (!dot) break;
                p = dot + 1;
                rem -= seg + 1;
            }
            continue;
        }
        break;
    }
    return 1;
}

static int try_parse_multi_dot_expr(Expr *e, const Token *tok, int *handled, int *out_sid) {
    Compiler *c = e->compiler;
    *handled = 0;
    *out_sid = -1;
    const char *first_dot = memchr(tok->start, '.', tok->len);
    if (!first_dot || first_dot == tok->start) return 1;
    size_t root_len = (size_t)(first_dot - tok->start);
    int root_slot = scope_find(c->scope, tok->start, root_len);
    if (root_slot < 0) return 1;
    int cur_sid = c->scope->struct_id[root_slot];
    if (cur_sid < 0 || cur_sid >= c->struct_count) return 1;
    /* Only intercept multi-dot chains (e.g. a.b.c or a.b.m()) here; single dot handled in caller. */
    size_t after_first_len = tok->len - root_len - 1;
    if (!memchr(first_dot + 1, '.', after_first_len)) return 1;
    if (emit(c, MOP_LOAD_LOCAL, root_slot, 0, 0) < 0) return 0;
    const char *p = first_dot + 1;
    size_t rem = after_first_len;
    while (rem > 0) {
        const char *dot = memchr(p, '.', rem);
        size_t seg = dot ? (size_t)(dot - p) : rem;
        int is_last = (dot == NULL);
        if (is_last && e->lexer.token.kind == TK_LP) {
            int dummy_t = MTYPE_UNKNOWN;
            if (!chain_emit_method_call(e, cur_sid, MTYPE_UNKNOWN, p, seg, &cur_sid, &dummy_t)) return 0;
        } else {
            if (!chain_emit_field_access(c, cur_sid, p, seg, &cur_sid)) return 0;
        }
        if (!dot) break;
        p = dot + 1;
        rem -= seg + 1;
    }
    *out_sid = cur_sid;
    *handled = 1;
    return 1;
}
