/* Indexed list assignment (arr[i] = val) and optional variable type hints (let x: int = 0). */

static int try_compile_indexed_assign(Compiler *c, const char *name, const char *rhs, int *handled) {
    const char *lb = strchr(name, '[');
    size_t nl = strlen(name);
    *handled = 0;
    if (!lb || nl <= 2 || name[nl - 1] != ']') return 1;
    char target_var[128], idx_expr[256];
    size_t vlen = (size_t)(lb - name);
    while (vlen && isspace((unsigned char)name[vlen - 1])) vlen--;
    if (vlen == 0 || vlen >= sizeof(target_var)) return 1;
    snprintf(target_var, sizeof(target_var), "%.*s", (int)vlen, name);
    snprintf(idx_expr, sizeof(idx_expr), "%.*s", (int)(nl - (size_t)(lb - name) - 2), lb + 1);
    int slot = scope_find(c->scope, target_var, strlen(target_var));
    if (slot < 0) { set_error(c, "unknown list variable"); return 0; }
    if (emit(c, MOP_LOAD_LOCAL, slot, 0, 0) < 0 ||
        !compile_expr(c, idx_expr) ||
        !compile_expr(c, rhs) ||
        emit(c, MOP_SYSCALL, 227, 3, 1) < 0 ||
        emit(c, MOP_STORE_LOCAL, slot, 0, 0) < 0) return 0;
    *handled = 1;
    return 1;
}

static int strip_var_type_hint(Compiler *c, char *name) {
    char *colon = strchr(name, ':');
    if (!colon) return 1;
    *colon = '\0';
    size_t tl = strlen(name);
    while (tl && isspace((unsigned char)name[tl - 1])) name[--tl] = '\0';
    if (tl == 0) { set_error(c, "invalid typed assignment target"); return 0; }
    return 1;
}
