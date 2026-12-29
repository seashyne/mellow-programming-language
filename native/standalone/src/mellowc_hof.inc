/* Bytecode lowering for functional list higher-order methods:
 *   - `xs.map(fn)` / `list.map(xs, fn)`
 *   - `xs.filter(fn)` / `list.filter(xs, fn)`
 *   - `xs.fold(init, fn)` / `xs.reduce(init, fn)` / `list.fold(xs, init, fn)`
 * Emits standard VM opcodes (`MOP_CALL_VAL`, `MOP_GETITEM`, `MOP_LEN`) so
 * named functions, inline lambdas, lexical closures, and method chaining work
 * seamlessly across `.mellow` and `.mai`. */

enum {
    MHOF_NONE = 0,
    MHOF_MAP = 1,
    MHOF_FILTER = 2,
    MHOF_FOLD = 3
};

static int lookup_hof_kind(const char *name, size_t len) {
    if (len == 3 && memcmp(name, "map", 3) == 0) return MHOF_MAP;
    if (len == 6 && memcmp(name, "filter", 6) == 0) return MHOF_FILTER;
    if (len == 4 && memcmp(name, "fold", 4) == 0) return MHOF_FOLD;
    if (len == 6 && memcmp(name, "reduce", 6) == 0) return MHOF_FOLD;
    return MHOF_NONE;
}

static int hof_alloc_slot(Compiler *c, const char *prefix, int seq) {
    char buf[48];
    snprintf(buf, sizeof(buf), "%s_%d", prefix, seq);
    return scope_slot(c->scope, buf, strlen(buf), 1);
}

/* Receiver list is already on top of stack (when `recv_on_stack == 1`), or
 * parsed as the first argument inside `(...)` (when `recv_on_stack == 0` for
 * `list.map(xs, fn)`). */
static int emit_hof_method(Expr *e, int hof_kind, int recv_on_stack, int *out_ret_type) {
    Compiler *c = e->compiler;
    int seq = (int)c->code_len;
    int lslot = hof_alloc_slot(c, "__hl", seq);
    int islot = hof_alloc_slot(c, "__hi", seq);
    int nslot = hof_alloc_slot(c, "__hn", seq);
    int fslot = hof_alloc_slot(c, "__hf", seq);
    int oslot = hof_alloc_slot(c, "__ho", seq);
    int eslot = (hof_kind == MHOF_FILTER) ? hof_alloc_slot(c, "__he", seq) : 0;
    if (lslot < 0 || islot < 0 || nslot < 0 || fslot < 0 || oslot < 0 || eslot < 0) {
        set_error(c, "too many variables in scope for higher-order method");
        return 0;
    }

    if (recv_on_stack) {
        if (emit(c, MOP_STORE_LOCAL, lslot, 0, 0) < 0) return 0;
    }
    lex_next(&e->lexer); /* consume '(' */
    if (!recv_on_stack) {
        if (!parse_expression(e, 0) || emit(c, MOP_STORE_LOCAL, lslot, 0, 0) < 0) return 0;
        if (!expect(e, TK_COMMA, "expected ',' after list argument")) return 0;
    }
    if (hof_kind == MHOF_FOLD) {
        if (!parse_expression(e, 0) || emit(c, MOP_STORE_LOCAL, oslot, 0, 0) < 0) return 0;
        if (!expect(e, TK_COMMA, "expected ',' before fold callback")) return 0;
    }
    if (!parse_expression(e, 0) || emit(c, MOP_STORE_LOCAL, fslot, 0, 0) < 0) return 0;
    if (!expect(e, TK_RP, "expected ')' after method arguments")) return 0;

    int z_const = add_const(c, mval_i64(0));
    int one_const = add_const(c, mval_i64(1));
    if (z_const < 0 || one_const < 0) return 0;

    if (emit(c, MOP_LOAD_LOCAL, lslot, 0, 0) < 0 ||
        emit(c, MOP_LEN, 0, 0, 0) < 0 ||
        emit(c, MOP_STORE_LOCAL, nslot, 0, 0) < 0 ||
        emit(c, MOP_PUSH_CONST, z_const, 0, 0) < 0 ||
        emit(c, MOP_STORE_LOCAL, islot, 0, 0) < 0) return 0;

    if (hof_kind != MHOF_FOLD) {
        if (emit(c, MOP_BUILD_LIST, 0, 0, 0) < 0 ||
            emit(c, MOP_STORE_LOCAL, oslot, 0, 0) < 0) return 0;
    }

    int loop_pc = (int)c->code_len;
    if (emit(c, MOP_LOAD_LOCAL, islot, 0, 0) < 0 ||
        emit(c, MOP_LOAD_LOCAL, nslot, 0, 0) < 0 ||
        emit(c, MOP_COMPARE, MCMP_LT, 0, 0) < 0) return 0;
    int jf = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);
    if (jf < 0) return 0;

    int skip_pc = -1;
    if (hof_kind == MHOF_MAP) {
        if (emit(c, MOP_LOAD_LOCAL, oslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, fslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, lslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, islot, 0, 0) < 0 ||
            emit(c, MOP_GETITEM, 0, 0, 0) < 0 ||
            emit(c, MOP_CALL_VAL, 1, 0, 0) < 0 ||
            emit(c, MOP_SYSCALL, 220, 2, 1) < 0 ||
            emit(c, MOP_STORE_LOCAL, oslot, 0, 0) < 0) return 0;
    } else if (hof_kind == MHOF_FILTER) {
        if (emit(c, MOP_LOAD_LOCAL, lslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, islot, 0, 0) < 0 ||
            emit(c, MOP_GETITEM, 0, 0, 0) < 0 ||
            emit(c, MOP_STORE_LOCAL, eslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, fslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, eslot, 0, 0) < 0 ||
            emit(c, MOP_CALL_VAL, 1, 0, 0) < 0) return 0;
        skip_pc = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);
        if (skip_pc < 0 ||
            emit(c, MOP_LOAD_LOCAL, oslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, eslot, 0, 0) < 0 ||
            emit(c, MOP_SYSCALL, 220, 2, 1) < 0 ||
            emit(c, MOP_STORE_LOCAL, oslot, 0, 0) < 0) return 0;
    } else {
        if (emit(c, MOP_LOAD_LOCAL, fslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, oslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, lslot, 0, 0) < 0 ||
            emit(c, MOP_LOAD_LOCAL, islot, 0, 0) < 0 ||
            emit(c, MOP_GETITEM, 0, 0, 0) < 0 ||
            emit(c, MOP_CALL_VAL, 2, 0, 0) < 0 ||
            emit(c, MOP_STORE_LOCAL, oslot, 0, 0) < 0) return 0;
    }

    if (skip_pc >= 0) c->code[skip_pc].a = (int32_t)c->code_len;
    if (emit(c, MOP_LOAD_LOCAL, islot, 0, 0) < 0 ||
        emit(c, MOP_PUSH_CONST, one_const, 0, 0) < 0 ||
        emit(c, MOP_ADD, 0, 0, 0) < 0 ||
        emit(c, MOP_STORE_LOCAL, islot, 0, 0) < 0 ||
        emit(c, MOP_JUMP, loop_pc, 0, 0) < 0) return 0;

    c->code[jf].a = (int32_t)c->code_len;
    if (emit(c, MOP_LOAD_LOCAL, oslot, 0, 0) < 0) return 0;
    *out_ret_type = (hof_kind == MHOF_FOLD) ? MTYPE_UNKNOWN : MTYPE_LIST;
    return 1;
}
