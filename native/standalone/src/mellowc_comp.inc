/* List comprehension compiler: [expr for x in iter] and [expr for x in iter if cond]. */

static const char *find_top_level_kw(const char *text, const char *kw) {
    size_t klen = strlen(kw);
    int depth = 0;
    char quote = 0;
    for (size_t i = 0; text[i]; ++i) {
        char ch = text[i];
        if (quote) {
            if (ch == '\\' && text[i + 1]) { i++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '(' || ch == '[' || ch == '{') { depth++; continue; }
        if ((ch == ')' || ch == ']' || ch == '}') && depth > 0) { depth--; continue; }
        if (depth == 0 && i > 0 && isspace((unsigned char)text[i - 1]) &&
            strncmp(text + i, kw, klen) == 0 && isspace((unsigned char)text[i + klen])) {
            return text + i;
        }
    }
    return NULL;
}

int try_compile_list_comprehension(Compiler *c, const char *text, int *handled) {
    *handled = 0;
    char buf[1024];
    snprintf(buf, sizeof(buf), "%s", text);
    char *t = (char *)trim(buf);
    size_t len = strlen(t);
    if (len < 10 || t[0] != '[' || t[len - 1] != ']') return 1;
    t[len - 1] = '\0';
    char *inner = (char *)trim(t + 1);
    const char *for_kw = find_top_level_kw(inner, "for");
    if (!for_kw) return 1;
    const char *in_kw = find_top_level_kw(for_kw + 3, "in");
    if (!in_kw) return 1;
    const char *if_kw = find_top_level_kw(in_kw + 2, "if");

    char elem_expr[512], var_name[128], iter_expr[512], cond_expr[512];
    snprintf(elem_expr, sizeof(elem_expr), "%.*s", (int)(for_kw - inner), inner);
    snprintf(var_name, sizeof(var_name), "%.*s", (int)(in_kw - (for_kw + 3)), for_kw + 3);
    if (if_kw) {
        snprintf(iter_expr, sizeof(iter_expr), "%.*s", (int)(if_kw - (in_kw + 2)), in_kw + 2);
        snprintf(cond_expr, sizeof(cond_expr), "%s", if_kw + 2);
    } else {
        snprintf(iter_expr, sizeof(iter_expr), "%s", in_kw + 2);
        cond_expr[0] = '\0';
    }
    const char *el = trim(elem_expr);
    char *vn = (char *)trim(var_name);
    char *it = (char *)trim(iter_expr);
    const char *cd = trim(cond_expr);
    {
        size_t l = strlen(vn);
        while (l && isspace((unsigned char)vn[l - 1])) vn[--l] = '\0';
        l = strlen(it);
        while (l && isspace((unsigned char)it[l - 1])) it[--l] = '\0';
    }
    if (!*el || !*vn || !*it) { set_error(c, "invalid list comprehension"); return 0; }

    int seq = (int)c->code_len;
    char out_name[48];
    snprintf(out_name, sizeof(out_name), "__comp_out_%d", seq);
    int out_slot = scope_slot(c->scope, out_name, strlen(out_name), 1);
    int vslot = scope_slot(c->scope, vn, strlen(vn), 1);
    if (out_slot < 0 || vslot < 0) { set_error(c, "too many variables in scope"); return 0; }
    if (emit(c, MOP_BUILD_LIST, 0, 0, 0) < 0 || emit(c, MOP_STORE_LOCAL, out_slot, 0, 0) < 0) return 0;

    size_t it_len = strlen(it);
    if (starts(it, "range(") && it_len >= 8 && it[it_len - 1] == ')') {
        char *parts[3] = {NULL, NULL, NULL};
        int nargs = 0;
        if (!split_range_args(c, it + 6, it + it_len - 1, parts, &nargs)) { free_parts(parts, nargs); return 0; }
        const char *se = nargs >= 2 ? parts[0] : "0";
        const char *ee = nargs >= 2 ? parts[1] : parts[0];
        const char *ste = nargs == 3 ? parts[2] : "1";
        char iname[40], ename[40], sname[40];
        snprintf(iname, sizeof(iname), "__ci_%d", seq);
        snprintf(ename, sizeof(ename), "__ce_%d", seq);
        snprintf(sname, sizeof(sname), "__cs_%d", seq);
        int islot = scope_slot(c->scope, iname, strlen(iname), 1);
        int eslot = scope_slot(c->scope, ename, strlen(ename), 1);
        int sslot = scope_slot(c->scope, sname, strlen(sname), 1);
        if (islot < 0 || eslot < 0 || sslot < 0 ||
            !compile_expr(c, se) || emit(c, MOP_STORE_LOCAL, islot, 0, 0) < 0 ||
            !compile_expr(c, ee) || emit(c, MOP_STORE_LOCAL, eslot, 0, 0) < 0 ||
            !compile_expr(c, ste) || emit(c, MOP_STORE_LOCAL, sslot, 0, 0) < 0) {
            free_parts(parts, nargs);
            return 0;
        }
        free_parts(parts, nargs);
        int loop = (int)c->code_len;
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        emit(c, MOP_LOAD_LOCAL, eslot, 0, 0);
        emit(c, MOP_COMPARE, MCMP_LT, 0, 0);
        int jf = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        emit(c, MOP_STORE_LOCAL, vslot, 0, 0);
        int skip = -1;
        if (*cd) {
            if (!compile_expr(c, cd)) return 0;
            skip = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);
        }
        emit(c, MOP_LOAD_LOCAL, out_slot, 0, 0);
        if (!compile_expr(c, el)) return 0;
        emit(c, MOP_SYSCALL, 220, 2, 1);
        emit(c, MOP_STORE_LOCAL, out_slot, 0, 0);
        if (skip >= 0) c->code[skip].a = (int32_t)c->code_len;
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        emit(c, MOP_LOAD_LOCAL, sslot, 0, 0);
        emit(c, MOP_ADD, 0, 0, 0);
        emit(c, MOP_STORE_LOCAL, islot, 0, 0);
        emit(c, MOP_JUMP, loop, 0, 0);
        c->code[jf].a = (int32_t)c->code_len;
    } else {
        char ivar[40], cvar[40];
        snprintf(ivar, sizeof(ivar), "__cidx_%d", seq);
        snprintf(cvar, sizeof(cvar), "__ccnt_%d", seq);
        int islot = scope_slot(c->scope, ivar, strlen(ivar), 1);
        int cslot = scope_slot(c->scope, cvar, strlen(cvar), 1);
        if (islot < 0 || cslot < 0 || !compile_expr(c, it) || emit(c, MOP_STORE_LOCAL, cslot, 0, 0) < 0) return 0;
        { int z = add_const(c, mval_i64(0)); emit(c, MOP_PUSH_CONST, z, 0, 0); emit(c, MOP_STORE_LOCAL, islot, 0, 0); }
        int loop = (int)c->code_len;
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        emit(c, MOP_LOAD_LOCAL, cslot, 0, 0);
        emit(c, MOP_LEN, 0, 0, 0);
        emit(c, MOP_COMPARE, MCMP_LT, 0, 0);
        int jf = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);
        emit(c, MOP_LOAD_LOCAL, cslot, 0, 0);
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        emit(c, MOP_GETITEM, 0, 0, 0);
        emit(c, MOP_STORE_LOCAL, vslot, 0, 0);
        int skip = -1;
        if (*cd) {
            if (!compile_expr(c, cd)) return 0;
            skip = emit(c, MOP_JUMP_IF_FALSE, 0, 0, 0);
        }
        emit(c, MOP_LOAD_LOCAL, out_slot, 0, 0);
        if (!compile_expr(c, el)) return 0;
        emit(c, MOP_SYSCALL, 220, 2, 1);
        emit(c, MOP_STORE_LOCAL, out_slot, 0, 0);
        if (skip >= 0) c->code[skip].a = (int32_t)c->code_len;
        emit(c, MOP_LOAD_LOCAL, islot, 0, 0);
        { int one = add_const(c, mval_i64(1)); emit(c, MOP_PUSH_CONST, one, 0, 0); }
        emit(c, MOP_ADD, 0, 0, 0);
        emit(c, MOP_STORE_LOCAL, islot, 0, 0);
        emit(c, MOP_JUMP, loop, 0, 0);
        c->code[jf].a = (int32_t)c->code_len;
    }

    if (emit(c, MOP_LOAD_LOCAL, out_slot, 0, 0) < 0) return 0;
    *handled = 1;
    return 1;
}
