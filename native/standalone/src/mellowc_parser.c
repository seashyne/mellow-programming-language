#include "mellowc_internal.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static int parse_expression(Expr *e, int min_prec);

static void set_error_expr(Expr *e, const char *message) {
    Compiler *c = e->compiler;
    int col = diag_compute_col(c, c->current_line, e->expr_text, e->lexer.token.start);
    set_error_at(c, c->current_line, col, message);
}

static int expect(Expr *e, TokenKind kind, const char *message) {
    if (e->lexer.token.kind != kind) {
        set_error_expr(e, message);
        return 0;
    }
    lex_next(&e->lexer);
    return 1;
}

#include "mellowc_methods.inc"
#include "mellowc_chain.inc"

/* Only treat '*' as list spread when it starts an element (after '[' or ','),
 * so arithmetic like [2 * 3, 4 * 5] is parsed as normal expressions. */
static int list_literal_has_spread(const char *p) {
    int depth = 0, quote = 0, at_elem_start = 1;
    for (; *p; ++p) {
        char ch = *p;
        if (quote) {
            if (ch == '\\' && p[1]) { p++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; at_elem_start = 0; continue; }
        if (ch == ' ' || ch == '\t') continue;
        if (ch == '(' || ch == '[' || ch == '{') { depth++; at_elem_start = 0; continue; }
        if (ch == ')' || ch == ']' || ch == '}') {
            if (depth == 0) return 0;
            depth--;
            at_elem_start = 0;
            continue;
        }
        if (depth == 0 && ch == ',') { at_elem_start = 1; continue; }
        if (depth == 0 && ch == '*' && at_elem_start) return 1;
        at_elem_start = 0;
    }
    return 0;
}

static int try_compile_ternary(Expr *e, int *handled) {
    Compiler *c = e->compiler;
    const char *start = e->lexer.token.start;
    *handled = 0;
    if (!start || !*start) return 1;
    int depth = 0, if_depth = 0;
    char quote = 0;
    const char *if_pos = NULL, *else_pos = NULL, *end = start;
    for (const char *p = start; *p; ++p) {
        char ch = *p;
        if (quote) {
            if (ch == '\\' && p[1]) { p++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '#' || (ch == '-' && p[1] == '-')) break;
        if (ch == '(' || ch == '[' || ch == '{') { depth++; continue; }
        if (ch == ')' || ch == ']' || ch == '}') {
            if (depth == 0) break;
            depth--; continue;
        }
        if (depth == 0 && (ch == ',' || ch == ':')) break;
        if (depth == 0) {
            int ok_l = (p == start) || (!isalnum((unsigned char)p[-1]) && p[-1] != '_');
            if (ok_l && strncmp(p, "if", 2) == 0 && (!p[2] || (!isalnum((unsigned char)p[2]) && p[2] != '_'))) {
                if (!if_pos) { if_pos = p; if_depth = 1; }
                else if_depth++;
                p++;
            } else if (ok_l && if_pos && strncmp(p, "else", 4) == 0 && (!p[4] || (!isalnum((unsigned char)p[4]) && p[4] != '_'))) {
                if_depth--;
                if (if_depth == 0) { else_pos = p; p += 3; continue; }
                p += 3;
            }
        }
        end = p + 1;
    }
    if (!if_pos || !else_pos) return 1;
    end = else_pos + 4;
    depth = 0; quote = 0;
    while (*end) {
        char ch = *end;
        if (quote) {
            if (ch == '\\' && end[1]) { end += 2; continue; }
            if (ch == quote) quote = 0;
        } else if (ch == '"' || ch == '\'') quote = ch;
        else if (ch == '#' || (ch == '-' && end[1] == '-')) break;
        else if (ch == '(' || ch == '[' || ch == '{') depth++;
        else if (ch == ')' || ch == ']' || ch == '}') { if (depth == 0) break; depth--; }
        else if (depth == 0 && (ch == ',' || ch == ':')) break;
        end++;
    }
    char true_buf[512], cond_buf[512], false_buf[512];
    snprintf(true_buf, sizeof(true_buf), "%.*s", (int)(if_pos - start), start);
    snprintf(cond_buf, sizeof(cond_buf), "%.*s", (int)(else_pos - (if_pos + 2)), if_pos + 2);
    snprintf(false_buf, sizeof(false_buf), "%.*s", (int)(end - (else_pos + 4)), else_pos + 4);
    if (!compile_expr(c, trim(cond_buf))) return 0;
    int jf = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);
    if (jf < 0 || !compile_expr(c, trim(true_buf))) return 0;
    int je = emit(c, MOP_JUMP, 0, 0, 0);
    if (je < 0) return 0;
    c->code[jf].a = (int32_t)c->code_len;
    if (!compile_expr(c, trim(false_buf))) return 0;
    c->code[je].a = (int32_t)c->code_len;
    e->lexer.cur = end;
    lex_next(&e->lexer);
    *handled = 1;
    return 1;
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
        if (ci < 0 || emit(c, MOP_PUSH_CONST, ci, 0, 0) < 0) return 0;
        return parse_postfix_chain(e, -1, MTYPE_STR);
    }
    if (token_is(&token, "true") || token_is(&token, "false") || token_is(&token, "none") || token_is(&token, "null") || token_is(&token, "nil")) {
        MValue v = (token_is(&token, "none") || token_is(&token, "null") || token_is(&token, "nil")) ? mval_none() : mval_bool(token_is(&token, "true"));
        int ci = add_const(c, v);
        lex_next(&e->lexer);
        return ci >= 0 && emit(c, MOP_PUSH_CONST, ci, 0, 0) >= 0;
    }
    if (token.kind == TK_MINUS || token.kind == TK_BNOT || token_is(&token, "not")) {
        int is_not = token_is(&token, "not");
        int is_bnot = (token.kind == TK_BNOT);
        lex_next(&e->lexer);
        if (is_not) return parse_primary(e) && emit(c, MOP_BOOL_NOT, 0, 0, 0) >= 0;
        if (is_bnot) return parse_primary(e) && emit(c, MOP_BIT_NOT, 0, 0, 0) >= 0;
        {
            int zero = add_const(c, mval_i64(0));
            if (emit(c, MOP_PUSH_CONST, zero, 0, 0) < 0 || !parse_primary(e)) return 0;
            return emit(c, MOP_SUB, 0, 0, 0) >= 0;
        }
    }
    if (token.kind == TK_LP) {
        lex_next(&e->lexer);
        if (!parse_expression(e, 0)) return 0;
        if (!expect(e, TK_RP, "expected ')'")) return 0;
        return parse_postfix_chain(e, -1, MTYPE_UNKNOWN);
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
        if (emit(c, MOP_BUILD_LIST, count, 0, 0) < 0) return 0;
        return parse_postfix_chain(e, -1, MTYPE_LIST);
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
            int call_val_is_global = 0;
            if (!id && sid < 0 && !fn && method_obj_slot < 0) {
                Function *pkg_fn = resolve_package_function(c, token.start, token.len);
                if (pkg_fn) {
                    fn = pkg_fn;
                } else {
                    int bm_handled = 0, bm_ret = MTYPE_UNKNOWN;
                    if (!try_compile_builtin_method_call(e, &token, &bm_handled, &bm_ret)) return 0;
                    if (bm_handled) return parse_postfix_chain(e, -1, bm_ret);
                    int vslot = scope_find(c->scope, token.start, token.len);
                    if (vslot >= 0) {
                        call_val_slot = vslot;
                    } else if (c->scope != &c->globals) {
                        vslot = scope_find(&c->globals, token.start, token.len);
                        if (vslot >= 0) { call_val_slot = vslot; call_val_is_global = 1; }
                    }
                }
            }
            if (call_val_slot >= 0) {
                if (call_val_is_global) c->uses_globals = 1;
                if (emit(c, call_val_is_global ? MOP_LOAD_GLOBAL : MOP_LOAD_LOCAL, call_val_slot, 0, 0) < 0) return 0;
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
            if (id) {
                if (emit(c, MOP_SYSCALL, id, argc, id == 1 ? 0 : 1) < 0) return 0;
                return parse_postfix_chain(e, -1, MTYPE_UNKNOWN);
            }
            if (sid >= 0) {
                if (argc != c->structs[sid].field_count) {
                    set_error_expr(e, "struct constructor argument count mismatch");
                    return 0;
                }
                if (emit(c, MOP_BUILD_LIST, argc, 0, 0) < 0) return 0;
                return parse_postfix_chain(e, sid, MTYPE_UNKNOWN);
            }
            if (method_fn) {
                if (emit(c, MOP_PUSH_CONST, method_fn->const_slot, 0, 0) < 0 ||
                    emit(c, MOP_CALL, argc, 0, 0) < 0) return 0;
                return parse_postfix_chain(e, chain_struct_from_type(c, method_fn->ret_type), method_type_from_name(method_fn->ret_type));
            }
            if (call_val_slot >= 0) {
                if (emit(c, MOP_CALL_VAL, argc, 0, 0) < 0) return 0;
                return parse_postfix_chain(e, -1, MTYPE_UNKNOWN);
            }
            if (!fn) { set_error_expr(e, "unknown function"); return 0; }
            if (emit(c, MOP_PUSH_CONST, fn->const_slot, 0, 0) < 0 ||
                emit(c, MOP_CALL, argc, 0, 0) < 0) return 0;
            return parse_postfix_chain(e, chain_struct_from_type(c, fn->ret_type), method_type_from_name(fn->ret_type));
        }
        {
            int64_t enum_val = 0;
            if (find_enum_value(c, token.start, token.len, &enum_val)) {
                int ci = add_const(c, mval_i64(enum_val));
                return ci >= 0 && emit(c, MOP_PUSH_CONST, ci, 0, 0) >= 0;
            }
            int md_handled = 0, md_sid = -1;
            if (!try_parse_multi_dot_expr(e, &token, &md_handled, &md_sid)) return 0;
            if (md_handled) return parse_postfix_chain(e, md_sid, MTYPE_UNKNOWN);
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
                    return parse_postfix_chain(e, chain_struct_from_type(c, c->structs[osid].field_types[fidx]), method_type_from_name(c->structs[osid].field_types[fidx]));
                }
            }
        }
        slot = scope_find(c->scope, token.start, token.len);
        if (slot < 0) {
            int tc_slot = -1;
            if (find_top_const(c, token.start, token.len, NULL, &tc_slot) >= 0 && tc_slot >= 0) {
                if (emit(c, MOP_PUSH_CONST, tc_slot, 0, 0) < 0) return 0;
                return parse_postfix_chain(e, -1, MTYPE_UNKNOWN);
            }
        }
        if (slot < 0 && c->scope != &c->globals) {
            int gslot = scope_find(&c->globals, token.start, token.len);
            if (gslot >= 0) {
                c->uses_globals = 1;
                if (emit(c, MOP_LOAD_GLOBAL, gslot, 0, 0) < 0) return 0;
                return parse_postfix_chain(e, c->globals.struct_id[gslot], MTYPE_UNKNOWN);
            }
            Function *fn = find_function(c, token.start, token.len);
            if (fn) return emit(c, MOP_PUSH_CONST, fn->const_slot, 0, 0) >= 0;
            gslot = scope_slot(&c->globals, token.start, token.len, 1);
            if (gslot >= 0) {
                c->uses_globals = 1;
                if (emit(c, MOP_LOAD_GLOBAL, gslot, 0, 0) < 0) return 0;
                return parse_postfix_chain(e, -1, MTYPE_UNKNOWN);
            }
        }
        if (slot < 0) {
            Function *fn = find_function(c, token.start, token.len);
            if (fn) return emit(c, MOP_PUSH_CONST, fn->const_slot, 0, 0) >= 0;
        }
        if (slot < 0) { set_error_expr(e, "unknown variable"); return 0; }
        if (emit(c, MOP_LOAD_LOCAL, slot, 0, 0) < 0) return 0;
        return parse_postfix_chain(e, c->scope->struct_id[slot], method_type_from_scope(c, slot));
    }
    set_error_expr(e, "expected expression");
    return 0;
}

static int precedence(Token *t) {
    if (token_is(t, "or")) return 1;
    if (token_is(t, "and")) return 2;
    if (t->kind==TK_EQ||t->kind==TK_NE||t->kind==TK_LT||t->kind==TK_LE||t->kind==TK_GT||t->kind==TK_GE||
        token_is(t, "in")||token_is(t, "not")) return 3;
    if (t->kind==TK_BOR) return 4;
    if (t->kind==TK_BXOR) return 5;
    if (t->kind==TK_BAND) return 6;
    if (t->kind==TK_SHL||t->kind==TK_SHR) return 7;
    if (t->kind==TK_PLUS||t->kind==TK_MINUS) return 8;
    if (t->kind==TK_STAR||t->kind==TK_SLASH||t->kind==TK_PERCENT) return 9;
    if (t->kind==TK_POW) return 10;
    return -1;
}

static int parse_expression(Expr *e, int min_prec) {
    Compiler *c = e->compiler;
    if (min_prec == 0) {
        int th = 0;
        if (!try_compile_ternary(e, &th)) return 0;
        if (th) return 1;
    }
    if (!parse_primary(e)) return 0;
    for (;;) {
        Token op = e->lexer.token;
        int prec = precedence(&op), opcode = -1, cmp = 0, is_in = 0, negate_in = 0;
        if (prec < min_prec) break;
        if (token_is(&op, "not")) {
            Lexer peek = e->lexer;
            lex_next(&peek);
            if (!token_is(&peek.token, "in")) break;
            e->lexer = peek;
            lex_next(&e->lexer);
            is_in = 1; negate_in = 1;
        } else if (token_is(&op, "in")) {
            lex_next(&e->lexer);
            is_in = 1;
        } else {
            lex_next(&e->lexer);
        }
        if (!parse_expression(e, op.kind == TK_POW ? prec : prec + 1)) return 0;
        if (is_in) {
            if (emit(c, MOP_SYSCALL, 335, 2, 1) < 0) return 0;
            if (negate_in && emit(c, MOP_BOOL_NOT, 0, 0, 0) < 0) return 0;
            continue;
        }
        if (op.kind==TK_PLUS) opcode=MOP_ADD; else if(op.kind==TK_MINUS) opcode=MOP_SUB;
        else if(op.kind==TK_STAR) opcode=MOP_MUL; else if(op.kind==TK_SLASH) opcode=MOP_DIV;
        else if(op.kind==TK_PERCENT) opcode=MOP_MOD; else if(op.kind==TK_POW) opcode=MOP_POW;
        else if(op.kind==TK_BAND) opcode=MOP_BIT_AND; else if(op.kind==TK_BOR) opcode=MOP_BIT_OR;
        else if(op.kind==TK_BXOR) opcode=MOP_BIT_XOR; else if(op.kind==TK_SHL) opcode=MOP_SHL;
        else if(op.kind==TK_SHR) opcode=MOP_SHR;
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
    e.expr_text = text;
    e.lexer.cur = text;
    e.lexer.line = c->current_line;
    lex_next(&e.lexer);
    if (!parse_expression(&e, 0)) return 0;
    if (e.lexer.token.kind != TK_EOF) {
        set_error_expr(&e, "unexpected trailing input after expression");
        return 0;
    }
    return 1;
}
