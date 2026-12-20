/* Indexed list assignment (arr[i] = val / arr[i] += val), struct field
 * assignment (p.x = val), and optional variable type hints (let x: int = 0). */

static int try_compile_indexed_assign(Compiler *c, const char *name, const char *op_str, const char *rhs, int *handled) {
    const char *lb = strchr(name, '[');
    size_t nl = strlen(name);
    *handled = 0;
    if (!lb || nl <= 2 || name[nl - 1] != ']') return 1;
    char target_var[128], idx_expr[256], desugared[512];
    size_t vlen = (size_t)(lb - name);
    while (vlen && isspace((unsigned char)name[vlen - 1])) vlen--;
    if (vlen == 0 || vlen >= sizeof(target_var)) return 1;
    snprintf(target_var, sizeof(target_var), "%.*s", (int)vlen, name);
    snprintf(idx_expr, sizeof(idx_expr), "%.*s", (int)(nl - (size_t)(lb - name) - 2), lb + 1);
    int slot = scope_find(c->scope, target_var, strlen(target_var));
    if (slot < 0) { set_error(c, "unknown list variable"); return 0; }
    if (c->scope->is_const[slot]) { set_error(c, "cannot mutate const variable"); return 0; }
    const char *val_expr = rhs;
    if (op_str && op_str[0]) {
        snprintf(desugared, sizeof(desugared), "%s %s (%s)", name, op_str, rhs);
        val_expr = desugared;
    }
    if (emit(c, MOP_LOAD_LOCAL, slot, 0, 0) < 0 ||
        !compile_expr(c, idx_expr) ||
        !compile_expr(c, val_expr) ||
        emit(c, MOP_SYSCALL, 227, 3, 1) < 0 ||
        emit(c, MOP_STORE_LOCAL, slot, 0, 0) < 0) return 0;
    *handled = 1;
    return 1;
}

static int try_compile_field_assign(Compiler *c, const char *name, const char *op_str, const char *rhs, int *handled) {
    const char *dot = strchr(name, '.');
    *handled = 0;
    if (!dot || dot == name || !dot[1]) return 1;
    size_t vlen = (size_t)(dot - name);
    int slot = scope_find(c->scope, name, vlen);
    if (slot < 0) return 1;
    int sid = c->scope->struct_id[slot];
    if (sid < 0 || sid >= c->struct_count) return 1;
    if (c->scope->is_const[slot]) { set_error(c, "cannot mutate field of const variable"); return 0; }
    const char *fname = dot + 1;
    int fidx = struct_field_index(&c->structs[sid], fname, strlen(fname));
    if (fidx < 0) { set_error(c, "unknown struct field"); return 0; }
    char desugared[512];
    const char *val_expr = rhs;
    if (op_str && op_str[0]) {
        snprintf(desugared, sizeof(desugared), "%s %s (%s)", name, op_str, rhs);
        val_expr = desugared;
    }
    int ci = add_const(c, mval_i64((int64_t)fidx));
    if (ci < 0 ||
        emit(c, MOP_LOAD_LOCAL, slot, 0, 0) < 0 ||
        emit(c, MOP_PUSH_CONST, ci, 0, 0) < 0 ||
        !compile_expr(c, val_expr) ||
        emit(c, MOP_SYSCALL, 227, 3, 1) < 0 ||
        emit(c, MOP_STORE_LOCAL, slot, 0, 0) < 0) return 0;
    *handled = 1;
    return 1;
}

static int strip_var_type_hint(Compiler *c, char *name, int *out_struct_id, char out_type[32]) {
    char *colon = strchr(name, ':');
    *out_struct_id = -1;
    if (out_type) out_type[0] = '\0';
    if (!colon) return 1;
    *colon = '\0';
    const char *tname = trim(colon + 1);
    if (*tname) {
        *out_struct_id = find_struct(c, tname, strlen(tname));
        if (out_type) snprintf(out_type, 32, "%s", tname);
    }
    size_t tl = strlen(name);
    while (tl && isspace((unsigned char)name[tl - 1])) name[--tl] = '\0';
    if (tl == 0) { set_error(c, "invalid typed assignment target"); return 0; }
    return 1;
}
