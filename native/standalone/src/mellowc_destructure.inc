/* Parallel assignment (let x, y = 1, 2; x, y = y, x; let a, b = pair)
 * and destructured for-loops (for i, v in enumerate(xs): / for a, b in pairs:). */

static int split_top_level_commas(const char *s, char out[][256], int max_items) {
    int count = 0, depth = 0;
    char quote = 0;
    const char *seg = s, *p = s;
    for (;; ++p) {
        char ch = *p;
        if (ch && quote) {
            if (ch == '\\' && p[1]) { p++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '(' || ch == '[' || ch == '{') { depth++; continue; }
        if ((ch == ')' || ch == ']' || ch == '}') && depth > 0) { depth--; continue; }
        if ((ch == ',' && depth == 0) || ch == '\0') {
            const char *a = seg, *b = p;
            while (a < b && isspace((unsigned char)*a)) a++;
            while (b > a && isspace((unsigned char)b[-1])) b--;
            if (a == b || count >= max_items || (size_t)(b - a) >= 256) return -1;
            snprintf(out[count], 256, "%.*s", (int)(b - a), a);
            count++;
            if (ch == '\0') break;
            seg = p + 1;
        }
    }
    return count;
}

static int try_compile_parallel_assign(Compiler *c, const char *lhs, const char *rhs, int *handled) {
    *handled = 0;
    if (!strchr(lhs, ',')) return 1;
    char names[16][256];
    char exprs[16][256];
    int n_names = split_top_level_commas(lhs, names, 16);
    if (n_names < 2) return 1;
    int slots[16];
    for (int i = 0; i < n_names; ++i) {
        int dummy_sid = -1;
        if (!strip_var_type_hint(c, names[i], &dummy_sid, NULL)) return 0;
        slots[i] = scope_slot(c->scope, names[i], strlen(names[i]), 1);
        if (slots[i] < 0) { set_error(c, "too many variables in scope"); return 0; }
        if (c->scope->is_const[slots[i]]) { set_error(c, "cannot reassign const variable"); return 0; }
    }
    int n_exprs = split_top_level_commas(rhs, exprs, 16);
    if (n_exprs < 1) { set_error(c, "invalid parallel assignment RHS"); return 0; }
    if (n_exprs == n_names) {
        /* Push all RHS values first so `a, b = b, a` swaps atomically. */
        for (int i = 0; i < n_exprs; ++i) {
            if (!compile_expr(c, exprs[i])) return 0;
        }
        for (int i = n_names - 1; i >= 0; --i) {
            if (emit(c, MOP_STORE_LOCAL, slots[i], 0, 0) < 0) return 0;
        }
    } else if (n_exprs == 1) {
        char uvar[48];
        snprintf(uvar, sizeof(uvar), "__unpack_%d", (int)c->code_len);
        int uslot = scope_slot(c->scope, uvar, strlen(uvar), 1);
        if (uslot < 0 || !compile_expr(c, exprs[0]) || emit(c, MOP_STORE_LOCAL, uslot, 0, 0) < 0) return 0;
        for (int i = 0; i < n_names; ++i) {
            int ci = add_const(c, mval_i64((int64_t)i));
            if (ci < 0 ||
                emit(c, MOP_LOAD_LOCAL, uslot, 0, 0) < 0 ||
                emit(c, MOP_PUSH_CONST, ci, 0, 0) < 0 ||
                emit(c, MOP_GETITEM, 0, 0, 0) < 0 ||
                emit(c, MOP_STORE_LOCAL, slots[i], 0, 0) < 0) return 0;
        }
    } else {
        set_error(c, "parallel assignment target/value count mismatch");
        return 0;
    }
    *handled = 1;
    return 1;
}

static int compile_destructured_for(Compiler *c, int *position, int end, int indent,
                                    const char *lhs, const char *iter, int depth) {
    char names[16][256];
    int n_names = split_top_level_commas(lhs, names, 16);
    if (n_names < 2) { set_error(c, "invalid destructured for loop variables"); return 0; }
    int slots[16];
    for (int i = 0; i < n_names; ++i) {
        slots[i] = scope_slot(c->scope, names[i], strlen(names[i]), 1);
        if (slots[i] < 0) { set_error(c, "too many variables in scope"); return 0; }
    }
    int seq = (int)c->code_len;
    char ivar[40], cvar[40], evar[40];
    snprintf(ivar, sizeof(ivar), "__eidx_%d", seq);
    snprintf(cvar, sizeof(cvar), "__ecnt_%d", seq);
    int islot = scope_slot(c->scope, ivar, strlen(ivar), 1);
    int cslot = scope_slot(c->scope, cvar, strlen(cvar), 1);
    if (islot < 0 || cslot < 0) { set_error(c, "too many variables in scope"); return 0; }

    size_t ilen = strlen(iter);
    int is_enum = (n_names == 2 && starts(iter, "enumerate(") && ilen >= 12 && iter[ilen - 1] == ')');
    char inner_buf[512];
    const char *src_expr = iter;
    if (is_enum) {
        snprintf(inner_buf, sizeof(inner_buf), "%.*s", (int)(ilen - 11), iter + 10);
        src_expr = trim(inner_buf);
    }
    if (!compile_expr(c, src_expr) || emit(c, MOP_STORE_LOCAL, cslot, 0, 0) < 0) return 0;
    { int z = add_const(c, mval_i64(0)); emit(c, MOP_PUSH_CONST, z, 0, 0); emit(c, MOP_STORE_LOCAL, islot, 0, 0); }

    int loop = (int)c->code_len;
    emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
    emit(c, MOP_LOAD_LOCAL, cslot, 0, 0);
    emit(c, MOP_LEN, 0, 0, 0);
    emit(c, MOP_COMPARE, MCMP_LT, 0, 0);
    int jf = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);

    if (is_enum) {
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        emit(c, MOP_STORE_LOCAL, slots[0], 0, 0);
        emit(c, MOP_LOAD_LOCAL, cslot, 0, 0);
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        emit(c, MOP_GETITEM, 0, 0, 0);
        emit(c, MOP_STORE_LOCAL, slots[1], 0, 0);
    } else {
        snprintf(evar, sizeof(evar), "__eelem_%d", seq);
        int eslot = scope_slot(c->scope, evar, strlen(evar), 1);
        if (eslot < 0) { set_error(c, "too many variables in scope"); return 0; }
        emit(c, MOP_LOAD_LOCAL, cslot, 0, 0);
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        emit(c, MOP_GETITEM, 0, 0, 0);
        emit(c, MOP_STORE_LOCAL, eslot, 0, 0);
        for (int k = 0; k < n_names; ++k) {
            int ci = add_const(c, mval_i64((int64_t)k));
            emit(c, MOP_LOAD_LOCAL, eslot, 0, 0);
            emit(c, MOP_PUSH_CONST, ci, 0, 0);
            emit(c, MOP_GETITEM, 0, 0, 0);
            emit(c, MOP_STORE_LOCAL, slots[k], 0, 0);
        }
    }

    (*position)++;
    if (!compile_block(c, position, end, indent + 4)) return 0;
    for (int j = 0; j < c->loop_continue_count[depth]; ++j)
        c->code[c->loop_continues[depth][j]].a = (int32_t)c->code_len;
    emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
    { int one = add_const(c, mval_i64(1)); emit(c, MOP_PUSH_CONST, one, 0, 0); }
    emit(c, MOP_ADD, 0, 0, 0);
    emit(c, MOP_STORE_LOCAL, islot, 0, 0);
    emit(c, MOP_JUMP, loop, 0, 0);
    c->code[jf].a = (int32_t)c->code_len;
    for (int j = 0; j < c->loop_break_count[depth]; ++j)
        c->code[c->loop_breaks[depth][j]].a = (int32_t)c->code_len;
    c->loop_depth--;
    return 1;
}
