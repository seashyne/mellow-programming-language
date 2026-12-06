#include "mellowc_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int parse_expression(Expr *e, int min_prec);

static int expect(Expr *e, TokenKind kind, const char *message) {
    if (e->lexer.token.kind != kind) {
        set_error(e->compiler, message);
        return 0;
    }
    lex_next(&e->lexer);
    return 1;
}

static int list_literal_has_spread(const char *p) {
    int depth = 0, quote = 0;
    for (; *p; ++p) {
        char ch = *p;
        if (quote) {
            if (ch == '\\' && p[1]) { p++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '(' || ch == '[' || ch == '{') { depth++; continue; }
        if (ch == ')' || ch == ']' || ch == '}') {
            if (depth == 0) return 0;
            depth--;
            continue;
        }
        if (depth == 0 && ch == '*') return 1;
    }
    return 0;
}

static int parse_primary(Expr *e) {
    Compiler *c = e->compiler;
    Token token = e->lexer.token;
    int slot;
    if (token.kind == TK_NUM) {
        int ci;
        MValue value;
        if (token.is_float) {
            if (!isfinite(token.number)) {
                set_error(c, "numeric literal is not finite");
                return 0;
            }
            value = mval_f64(token.number);
        } else {
            int64_t integer;
            if (!parse_integer_literal(&token, &integer)) {
                set_error(c, "integer literal is outside the signed 64-bit range");
                return 0;
            }
            value = mval_i64(integer);
        }
        ci = add_const(c, value);
        lex_next(&e->lexer);
        return ci >= 0 && emit(c, MOP_PUSH_CONST, ci, 0, 0) >= 0;
    }
    if (token.kind == TK_STR) {
        int ci = add_const(c, owned_unescaped_string(token.start, token.len));
        lex_next(&e->lexer);
        return ci >= 0 && emit(c, MOP_PUSH_CONST, ci, 0, 0) >= 0;
    }
    if (token_is(&token, "true") || token_is(&token, "false") || token_is(&token, "none") || token_is(&token, "null")) {
        MValue v = (token_is(&token, "none") || token_is(&token, "null")) ? mval_none() : mval_bool(token_is(&token, "true"));
        int ci = add_const(c, v);
        lex_next(&e->lexer);
        return ci >= 0 && emit(c, MOP_PUSH_CONST, ci, 0, 0) >= 0;
    }
    if (token.kind == TK_MINUS || token_is(&token, "not")) {
        int is_not = token_is(&token, "not");
        lex_next(&e->lexer);
        if (is_not) return parse_primary(e) && emit(c, MOP_BOOL_NOT, 0, 0, 0) >= 0;
        {
            int zero = add_const(c, mval_i64(0));
            if (emit(c, MOP_PUSH_CONST, zero, 0, 0) < 0 || !parse_primary(e)) return 0;
            return emit(c, MOP_SUB, 0, 0, 0) >= 0;
        }
    }
    if (token.kind == TK_LP) {
        lex_next(&e->lexer);
        if (!parse_expression(e, 0)) return 0;
        return expect(e, TK_RP, "expected ')'");
    }
    if (token.kind == TK_LB) {
        int count = 0;
        int has_spread = list_literal_has_spread(token.start + 1);
        lex_next(&e->lexer);
        if (has_spread) {
            int has_acc = 0, group = 0;
            while (e->lexer.token.kind != TK_RB && e->lexer.token.kind != TK_EOF) {
                if (e->lexer.token.kind == TK_STAR) {
                    lex_next(&e->lexer);
                    if (group) {
                        if (emit(c, MOP_BUILD_LIST, group, 0, 0) < 0) return 0;
                        if (has_acc && emit(c, MOP_SYSCALL, 240, 2, 1) < 0) return 0;
                        has_acc = 1;
                        group = 0;
                    } else if (!has_acc) {
                        if (emit(c, MOP_BUILD_LIST, 0, 0, 0) < 0) return 0;
                        has_acc = 1;
                    }
                    if (!parse_expression(e, 0)) return 0;
                    if (emit(c, MOP_SYSCALL, 240, 2, 1) < 0) return 0;
                } else {
                    if (!parse_expression(e, 0)) return 0;
                    group++;
                }
                if (e->lexer.token.kind != TK_COMMA) break;
                lex_next(&e->lexer);
            }
            if (!expect(e, TK_RB, "expected ']'")) return 0;
            if (group) {
                if (emit(c, MOP_BUILD_LIST, group, 0, 0) < 0) return 0;
                if (has_acc && emit(c, MOP_SYSCALL, 240, 2, 1) < 0) return 0;
                has_acc = 1;
            }
            if (!has_acc && emit(c, MOP_BUILD_LIST, 0, 0, 0) < 0) return 0;
            return 1;
        }
        while (e->lexer.token.kind != TK_RB && e->lexer.token.kind != TK_EOF) {
            if (!parse_expression(e, 0)) return 0;
            count++;
            if (e->lexer.token.kind != TK_COMMA) break;
            lex_next(&e->lexer);
        }
        if (!expect(e, TK_RB, "expected ']'")) return 0;
        return emit(c, MOP_BUILD_LIST, count, 0, 0) >= 0;
    }
    if (token.kind == TK_LC) {
        int count = 0;
        lex_next(&e->lexer);
        while (e->lexer.token.kind != TK_RC && e->lexer.token.kind != TK_EOF) {
            if (!parse_expression(e, 0) || !expect(e, TK_COLON, "expected ':' in map") ||
                !parse_expression(e, 0)) return 0;
            count++;
            if (e->lexer.token.kind != TK_COMMA) break;
            lex_next(&e->lexer);
        }
        if (!expect(e, TK_RC, "expected '}'")) return 0;
        return emit(c, MOP_BUILD_MAP, count, 0, 0) >= 0;
    }
    if (token.kind == TK_ID) {
        if (token_is(&token, "lambda") ||
            ((token_is(&token, "fn") || token_is(&token, "skill")) && *e->lexer.cur == '(')) {
            const char *rest = e->lexer.cur;
            int depth = 0;
            const char *colon = NULL;
            for (const char *p = rest; *p; ++p) {
                if (*p == '(') depth++;
                else if (*p == ')' && depth > 0) depth--;
                else if (*p == ':' && depth == 0) { colon = p; break; }
            }
            if (colon) {
                char params_src[256], body_src[512];
                snprintf(params_src, sizeof(params_src), "%.*s", (int)(colon - rest), rest);
                const char *bstart = colon + 1;
                const char *bend = bstart;
                int bdepth = 0;
                char bq = 0;
                while (*bend) {
                    if (bq) {
                        if (*bend == '\\' && bend[1]) { bend += 2; continue; }
                        if (*bend == bq) bq = 0;
                    } else if (*bend == '"' || *bend == '\'') {
                        bq = *bend;
                    } else if (*bend == '(' || *bend == '[' || *bend == '{') {
                        bdepth++;
                    } else if (*bend == ')' || *bend == ']' || *bend == '}') {
                        if (bdepth == 0) break;
                        bdepth--;
                    } else if (*bend == ',' && bdepth == 0) {
                        break;
                    }
                    bend++;
                }
                snprintf(body_src, sizeof(body_src), "%.*s", (int)(bend - bstart), bstart);
                e->lexer.cur = bend;
                lex_next(&e->lexer);
                return compile_inline_lambda(c, params_src, trim(body_src));
            }
        }
        lex_next(&e->lexer);
        if (token_is(&token, "get") || token_is(&token, "call")) {
            Token target = e->lexer.token;
            int argc = 0, id;
            if (target.kind != TK_ID || !memchr(target.start, '.', target.len)) {
                set_error(c, "expected module.function after get");
                return 0;
            }
            id = resolve_builtin_id(c, target.start, target.len);
            if (!id) {
                set_error(c, "unknown native module function");
                return 0;
            }
            lex_next(&e->lexer);
            if (e->lexer.token.kind == TK_LP) {
                lex_next(&e->lexer);
                while (e->lexer.token.kind != TK_RP && e->lexer.token.kind != TK_EOF) {
                    if (!parse_expression(e, 0)) return 0;
                    argc++;
                    if (e->lexer.token.kind != TK_COMMA) break;
                    lex_next(&e->lexer);
                }
                if (!expect(e, TK_RP, "expected ')' after arguments")) return 0;
            }
            return emit(c, MOP_SYSCALL, id, argc, 1) >= 0;
        }
        if (e->lexer.token.kind == TK_LP) {
            int argc = 0, id = resolve_builtin_id(c, token.start, token.len);
            int sid = find_struct(c, token.start, token.len);
            Function *fn = find_function(c, token.start, token.len);
            int method_obj_slot = -1;
            Function *method_fn = NULL;
            if (!id && sid < 0 && !fn) {
                const char *dot = memchr(token.start, '.', token.len);
                if (dot && dot > token.start && (size_t)(dot - token.start) + 1 < token.len) {
                    int oslot = scope_find(c->scope, token.start, (size_t)(dot - token.start));
                    if (oslot >= 0 && c->scope->struct_id[oslot] >= 0) {
                        char mname[128];
                        int osid = c->scope->struct_id[oslot];
                        size_t mlen = token.len - (size_t)(dot - token.start) - 1;
                        snprintf(mname, sizeof(mname), "%s__%.*s",
                                 c->structs[osid].name, (int)mlen, dot + 1);
                        method_fn = find_function(c, mname, strlen(mname));
                        if (method_fn) method_obj_slot = oslot;
                    }
                }
            }
            int call_val_slot = -1;
            if (!id && sid < 0 && !fn && method_obj_slot < 0) {
                Function *pkg_fn = resolve_package_function(c, token.start, token.len);
                if (pkg_fn) {
                    fn = pkg_fn;
                } else {
                    int vslot = scope_find(c->scope, token.start, token.len);
                    if (vslot < 0 && c->scope != &c->globals) vslot = scope_find(&c->globals, token.start, token.len);
                    if (vslot >= 0) call_val_slot = vslot;
                }
            }
            if (call_val_slot >= 0) {
                if (emit(c, MOP_LOAD_LOCAL, call_val_slot, 0, 0) < 0) return 0;
            }
            if (method_obj_slot >= 0) {
                if (emit(c, MOP_LOAD_LOCAL, method_obj_slot, 0, 0) < 0) return 0;
                argc = 1;
            }
            lex_next(&e->lexer);
            while (e->lexer.token.kind != TK_RP && e->lexer.token.kind != TK_EOF) {
                if (!parse_expression(e, 0)) return 0;
                argc++;
                if (e->lexer.token.kind != TK_COMMA) break;
                lex_next(&e->lexer);
            }
            if (!expect(e, TK_RP, "expected ')' after arguments")) return 0;
            if (id) return emit(c, MOP_SYSCALL, id, argc, id == 1 ? 0 : 1) >= 0;
            if (sid >= 0) {
                if (argc != c->structs[sid].field_count) {
                    set_error(c, "struct constructor argument count mismatch");
                    return 0;
                }
                return emit(c, MOP_BUILD_LIST, argc, 0, 0) >= 0;
            }
            if (method_fn) {
                if (emit(c, MOP_PUSH_CONST, method_fn->const_slot, 0, 0) < 0) return 0;
                return emit(c, MOP_CALL, argc, 0, 0) >= 0;
            }
            if (call_val_slot >= 0) {
                return emit(c, MOP_CALL_VAL, argc, 0, 0) >= 0;
            }
            if (!fn) { set_error(c, "unknown function"); return 0; }
            if (emit(c, MOP_PUSH_CONST, fn->const_slot, 0, 0) < 0) return 0;
            return emit(c, MOP_CALL, argc, 0, 0) >= 0;
        }
        {
            int64_t enum_val = 0;
            if (find_enum_value(c, token.start, token.len, &enum_val)) {
                int ci = add_const(c, mval_i64(enum_val));
                return ci >= 0 && emit(c, MOP_PUSH_CONST, ci, 0, 0) >= 0;
            }
            const char *dot = memchr(token.start, '.', token.len);
            if (dot && dot > token.start && (size_t)(dot - token.start) + 1 < token.len) {
                int oslot = scope_find(c->scope, token.start, (size_t)(dot - token.start));
                if (oslot >= 0 && c->scope->struct_id[oslot] >= 0) {
                    int osid = c->scope->struct_id[oslot];
                    size_t flen = token.len - (size_t)(dot - token.start) - 1;
                    int fidx = struct_field_index(&c->structs[osid], dot + 1, flen);
                    if (fidx < 0) { set_error(c, "unknown struct field"); return 0; }
                    int ci = add_const(c, mval_i64((int64_t)fidx));
                    if (ci < 0 ||
                        emit(c, MOP_LOAD_LOCAL, oslot, 0, 0) < 0 ||
                        emit(c, MOP_PUSH_CONST, ci, 0, 0) < 0 ||
                        emit(c, MOP_GETITEM, 0, 0, 0) < 0) return 0;
                    goto parse_post_index;
                }
            }
        }
        slot = scope_find(c->scope, token.start, token.len);
        if (slot < 0 && c->scope != &c->globals) slot = scope_find(&c->globals, token.start, token.len);
        if (slot < 0 && c->scope != &c->globals) slot = scope_slot(&c->globals, token.start, token.len, 1);
        if (slot < 0) {
            Function *fn = find_function(c, token.start, token.len);
            if (fn) return emit(c, MOP_PUSH_CONST, fn->const_slot, 0, 0) >= 0;
        }
        if (slot < 0) { set_error(c, "unknown variable"); return 0; }
        if (emit(c, MOP_LOAD_LOCAL, slot, 0, 0) < 0) return 0;
    parse_post_index:
        while (e->lexer.token.kind == TK_LB) {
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
                    set_error(c, "slice step is not supported by the native runtime");
                    return 0;
                }
                if (!expect(e, TK_RB, "expected ']' after slice")) return 0;
                if (emit(c, MOP_SYSCALL, 230, have_stop ? 3 : 2, 1) < 0) return 0;
            } else {
                if (!expect(e, TK_RB, "expected ']' after index")) return 0;
                if (emit(c, MOP_GETITEM, 0, 0, 0) < 0) return 0;
            }
        }
        return 1;
    }
    set_error(c, "expected expression");
    return 0;
}

static int precedence(Token *t) {
    if (token_is(t, "or")) return 1;
    if (token_is(t, "and")) return 2;
    if (t->kind==TK_EQ||t->kind==TK_NE||t->kind==TK_LT||t->kind==TK_LE||t->kind==TK_GT||t->kind==TK_GE) return 3;
    if (t->kind==TK_PLUS||t->kind==TK_MINUS) return 4;
    if (t->kind==TK_STAR||t->kind==TK_SLASH||t->kind==TK_PERCENT) return 5;
    if (t->kind==TK_POW) return 6;
    return -1;
}

static int parse_expression(Expr *e, int min_prec) {
    Compiler *c = e->compiler;
    if (!parse_primary(e)) return 0;
    for (;;) {
        Token op = e->lexer.token;
        int prec = precedence(&op), opcode = -1, cmp = 0;
        if (prec < min_prec) break;
        lex_next(&e->lexer);
        if (!parse_expression(e, op.kind == TK_POW ? prec : prec + 1)) return 0;
        if (op.kind==TK_PLUS) opcode=MOP_ADD; else if(op.kind==TK_MINUS) opcode=MOP_SUB;
        else if(op.kind==TK_STAR) opcode=MOP_MUL; else if(op.kind==TK_SLASH) opcode=MOP_DIV;
        else if(op.kind==TK_PERCENT) opcode=MOP_MOD; else if(op.kind==TK_POW) opcode=MOP_POW;
        else if(token_is(&op,"and")) opcode=MOP_BOOL_AND;
        else if(token_is(&op,"or")) opcode=MOP_BOOL_OR;
        else {
            opcode=MOP_COMPARE;
            if(op.kind==TK_EQ)cmp=MCMP_EQ; else if(op.kind==TK_NE)cmp=MCMP_NE;
            else if(op.kind==TK_LT)cmp=MCMP_LT; else if(op.kind==TK_LE)cmp=MCMP_LE;
            else if(op.kind==TK_GT)cmp=MCMP_GT; else cmp=MCMP_GE;
        }
        if (emit(c, opcode, cmp, 0, 0) < 0) return 0;
    }
    return 1;
}

int compile_expr(Compiler *c, const char *text) {
    int comp_handled = 0;
    if (!try_compile_list_comprehension(c, text, &comp_handled)) return 0;
    if (comp_handled) return 1;
    Expr e;
    e.compiler = c;
    e.lexer.cur = text;
    e.lexer.line = c->current_line;
    lex_next(&e.lexer);
    if (!parse_expression(&e, 0)) return 0;
    if (e.lexer.token.kind != TK_EOF) {
        set_error(c, "unexpected trailing input after expression");
        return 0;
    }
    return 1;
}
