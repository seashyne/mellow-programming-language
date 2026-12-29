/* Ergonomic method syntax for `list`, `str`, and `map` values
 * (`xs.push(x)`, `xs.len()`, `s.trim().upper()`, `[3, 1, 2].sorted().reversed()`, ...).
 * Reuses existing stdlib syscalls so both the C VM and Cranelift stay in sync. */

enum {
    MTYPE_UNKNOWN = 0,
    MTYPE_STR = 1,
    MTYPE_LIST = 2
};

typedef struct {
    const char *name;
    int syscall_id;
    int min_args;
    int max_args;
    int ret_type;
    int is_mutating;
} BuiltinMethodSpec;

static int method_type_from_name(const char *tname) {
    if (!tname || !*tname) return MTYPE_UNKNOWN;
    if (strcmp(tname, "str") == 0 || strcmp(tname, "string") == 0) return MTYPE_STR;
    if (strcmp(tname, "list") == 0) return MTYPE_LIST;
    return MTYPE_UNKNOWN;
}

static int method_type_from_scope(Compiler *c, int slot) {
    if (!c || !c->scope || slot < 0 || slot >= c->scope->len) return MTYPE_UNKNOWN;
    int t = method_type_from_name(c->scope->var_type[slot]);
    if (t != MTYPE_UNKNOWN) return t;
    if (c->scope->i64_list_len[slot] > 0) return MTYPE_LIST;
    return MTYPE_UNKNOWN;
}

static int lookup_builtin_method(int recv_type, const char *name, size_t len,
                                 int *out_ret_type, int *out_min, int *out_max, int *out_mut) {
    static const BuiltinMethodSpec kMethods[] = {
        {"len",         2,   0, 0, MTYPE_UNKNOWN, 0},
        {"lower",       201, 0, 0, MTYPE_STR,     0},
        {"upper",       202, 0, 0, MTYPE_STR,     0},
        {"trim",        203, 0, 0, MTYPE_STR,     0},
        {"replace",     204, 2, 2, MTYPE_STR,     0},
        {"split",       206, 0, 1, MTYPE_LIST,    0},
        {"join",        207, 1, 1, MTYPE_STR,     0},
        {"starts_with", 208, 1, 1, MTYPE_UNKNOWN, 0},
        {"ends_with",   209, 1, 1, MTYPE_UNKNOWN, 0},
        {"repeat",      211, 1, 1, MTYPE_STR,     0},
        {"pad_left",    212, 2, 2, MTYPE_STR,     0},
        {"pad_right",   213, 2, 2, MTYPE_STR,     0},
        {"format",      214, 0, 8, MTYPE_STR,     0},
        {"push",        220, 1, 1, MTYPE_LIST,    1},
        {"pop",         221, 0, 0, MTYPE_UNKNOWN, 0},
        {"insert",      223, 2, 2, MTYPE_LIST,    1},
        {"remove",      224, 1, 1, MTYPE_LIST,    1},
        {"has",         225, 1, 1, MTYPE_UNKNOWN, 0},
        {"sort",        226, 0, 1, MTYPE_LIST,    1},
        {"set",         227, 2, 2, MTYPE_LIST,    1},
        {"reverse",     231, 0, 0, MTYPE_LIST,    1},
        {"count",       233, 1, 1, MTYPE_UNKNOWN, 0},
        {"enumerate",   234, 0, 0, MTYPE_LIST,    0},
        {"zip",         235, 1, 1, MTYPE_LIST,    0},
        {"sorted",      236, 0, 1, MTYPE_LIST,    0},
        {"reversed",    237, 0, 0, MTYPE_LIST,    0},
        {"any",         238, 0, 0, MTYPE_UNKNOWN, 0},
        {"all",         239, 0, 0, MTYPE_UNKNOWN, 0},
        {"sum",         242, 0, 1, MTYPE_UNKNOWN, 0},
        {NULL, 0, 0, 0, 0, 0}
    };
    if (len == 8 && memcmp(name, "contains", 8) == 0) {
        if (out_ret_type) *out_ret_type = MTYPE_UNKNOWN;
        if (out_min) *out_min = 1;
        if (out_max) *out_max = 1;
        if (out_mut) *out_mut = 0;
        return recv_type == MTYPE_STR ? 210 : 225;
    }
    if (len == 4 && memcmp(name, "find", 4) == 0) {
        if (out_ret_type) *out_ret_type = MTYPE_UNKNOWN;
        if (out_min) *out_min = 1;
        if (out_max) *out_max = 1;
        if (out_mut) *out_mut = 0;
        return recv_type == MTYPE_STR ? 205 : 229;
    }
    for (int i = 0; kMethods[i].name; ++i) {
        if (strlen(kMethods[i].name) == len && memcmp(kMethods[i].name, name, len) == 0) {
            if (out_ret_type) *out_ret_type = kMethods[i].ret_type;
            if (out_min) *out_min = kMethods[i].min_args;
            if (out_max) *out_max = kMethods[i].max_args;
            if (out_mut) *out_mut = kMethods[i].is_mutating;
            return kMethods[i].syscall_id;
        }
    }
    return 0;
}

static int emit_builtin_method_call_args(Expr *e, int syscall_id, int min_args, int max_args) {
    Compiler *c = e->compiler;
    int argc = 1; /* receiver is already pushed onto the stack */
    lex_next(&e->lexer); /* consume '(' */
    while (e->lexer.token.kind != TK_RP && e->lexer.token.kind != TK_EOF) {
        if (!parse_expression(e, 0)) return 0;
        argc++;
        if (e->lexer.token.kind != TK_COMMA) break;
        lex_next(&e->lexer);
        if (e->lexer.token.kind == TK_RP) break;
    }
    if (!expect(e, TK_RP, "expected ')' after method arguments")) return 0;
    int extra = argc - 1;
    if (extra < min_args || extra > max_args) {
        set_error(c, "wrong number of arguments for method");
        return 0;
    }
    return emit(c, MOP_SYSCALL, syscall_id, argc, 1) >= 0;
}

#include "mellowc_hof.inc"

static int try_compile_builtin_method_call(Expr *e, const Token *tok, int *handled, int *out_type) {
    Compiler *c = e->compiler;
    *handled = 0;
    *out_type = MTYPE_UNKNOWN;
    const char *dot = memchr(tok->start, '.', tok->len);
    if (!dot || dot == tok->start || (size_t)(dot - tok->start) + 1 >= tok->len) return 1;
    size_t root_len = (size_t)(dot - tok->start);
    const char *mname = dot + 1;
    size_t mlen = tok->len - root_len - 1;
    if (memchr(mname, '.', mlen)) return 1;
    int hof_k = lookup_hof_kind(mname, mlen);
    int slot = scope_find(c->scope, tok->start, root_len);
    int is_global = 0;
    if (slot < 0 && c->scope != &c->globals) {
        int gslot = scope_find(&c->globals, tok->start, root_len);
        if (gslot >= 0) { slot = gslot; is_global = 1; }
    }
    if (slot < 0 && hof_k != MHOF_NONE && root_len == 4 && memcmp(tok->start, "list", 4) == 0) {
        if (!emit_hof_method(e, hof_k, 0, out_type)) return 0;
        *handled = 1;
        return 1;
    }
    Scope *owner = is_global ? &c->globals : c->scope;
    if (slot < 0 || owner->struct_id[slot] >= 0) return 1;
    if (is_global) c->uses_globals = 1;
    if (hof_k != MHOF_NONE) {
        if (emit(c, is_global ? MOP_LOAD_GLOBAL : MOP_LOAD_LOCAL, slot, 0, 0) < 0) return 0;
        if (!emit_hof_method(e, hof_k, 1, out_type)) return 0;
        *handled = 1;
        return 1;
    }
    int recv_type = is_global ? method_type_from_name(c->globals.var_type[slot])
                              : method_type_from_scope(c, slot);
    int ret_type = MTYPE_UNKNOWN, min_a = 0, max_a = 0, is_mut = 0;
    int sys_id = lookup_builtin_method(recv_type, mname, mlen, &ret_type, &min_a, &max_a, &is_mut);
    if (!sys_id) return 1;
    (void)is_mut;
    if (emit(c, is_global ? MOP_LOAD_GLOBAL : MOP_LOAD_LOCAL, slot, 0, 0) < 0) return 0;
    if (!emit_builtin_method_call_args(e, sys_id, min_a, max_a)) return 0;
    *out_type = ret_type;
    *handled = 1;
    return 1;
}

/* Rewrites standalone `xs.push(v)` / `xs.sort()` / ... statements into
 * `xs = list.push(xs, v)` so value-semantic std.list works naturally. */
int try_compile_mutating_method_stmt(Compiler *c, const char *text, int *handled) {
    *handled = 0;
    if (!text) return 1;
    size_t n = strlen(text);
    if (n < 5 || text[n - 1] != ')') return 1;
    const char *lp = strchr(text, '(');
    if (!lp || lp <= text + 2) return 1;
    /* Require the closing ')' of this call to be the final character of the line. */
    int depth = 0;
    char quote = 0;
    const char *p = lp;
    for (; *p; ++p) {
        if (quote) {
            if (*p == '\\' && p[1]) { p++; continue; }
            if (*p == quote) quote = 0;
            continue;
        }
        if (*p == '"' || *p == '\'') { quote = *p; continue; }
        if (*p == '(') depth++;
        else if (*p == ')') { depth--; if (depth == 0) break; }
    }
    if (p != text + n - 1) return 1;

    const char *dot = memchr(text, '.', (size_t)(lp - text));
    if (!dot || dot == text || memchr(dot + 1, '.', (size_t)(lp - dot - 1))) return 1;
    size_t var_len = (size_t)(dot - text);
    for (size_t i = 0; i < var_len; ++i) {
        char ch = text[i];
        if (i == 0 ? !(isalpha((unsigned char)ch) || ch == '_') : !(isalnum((unsigned char)ch) || ch == '_'))
            return 1;
    }
    const char *mname = dot + 1;
    size_t mlen = (size_t)(lp - mname);
    int slot = scope_find(c->scope, text, var_len);
    if (slot < 0 || c->scope->struct_id[slot] >= 0) return 1;
    int min_a = 0, max_a = 0, is_mut = 0, ret_type = MTYPE_UNKNOWN;
    int sys_id = lookup_builtin_method(method_type_from_scope(c, slot), mname, mlen,
                                       &ret_type, &min_a, &max_a, &is_mut);
    if (!sys_id || !is_mut) return 1;
    (void)ret_type;
    if (c->scope->is_const[slot]) {
        set_error(c, "cannot mutate const variable");
        return 0;
    }
    if (emit(c, MOP_LOAD_LOCAL, slot, 0, 0) < 0) return 0;
    int argc = 1;
    Expr e;
    e.compiler = c;
    e.expr_text = text;
    e.lexer.cur = lp + 1;
    e.lexer.line = c->current_line;
    lex_next(&e.lexer);
    while (e.lexer.token.kind != TK_RP && e.lexer.token.kind != TK_EOF) {
        if (!parse_expression(&e, 0)) return 0;
        argc++;
        if (e.lexer.token.kind != TK_COMMA) break;
        lex_next(&e.lexer);
        if (e.lexer.token.kind == TK_RP) break;
    }
    if (!expect(&e, TK_RP, "expected ')' after method arguments")) return 0;
    int extra = argc - 1;
    if (extra < min_a || extra > max_a) {
        set_error(c, "wrong number of arguments for method");
        return 0;
    }
    if (emit(c, MOP_SYSCALL, sys_id, argc, 1) < 0 ||
        emit(c, MOP_STORE_LOCAL, slot, 0, 0) < 0) return 0;
    *handled = 1;
    return 1;
}
