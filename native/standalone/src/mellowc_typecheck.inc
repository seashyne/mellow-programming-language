/* Lightweight static type inference and annotation checking.
 * Checks explicit type annotations (let x: int = ..., const s: str = ...,
 * fn f(...) -> int) and rejects clear compile-time mismatches while allowing
 * untyped/dynamic expressions and int -> float widening without friction. */

static void tc_norm(const char *raw, char out[32]) {
    if (!raw) { out[0] = '\0'; return; }
    while (*raw && isspace((unsigned char)*raw)) raw++;
    size_t n = strlen(raw);
    while (n > 0 && isspace((unsigned char)raw[n - 1])) n--;
    if (n >= 32) n = 31;
    memcpy(out, raw, n);
    out[n] = '\0';
    if (strcmp(out, "i64") == 0 || strcmp(out, "i32") == 0 || strcmp(out, "int64") == 0)
        strcpy(out, "int");
    else if (strcmp(out, "f64") == 0 || strcmp(out, "f32") == 0 || strcmp(out, "double") == 0)
        strcpy(out, "float");
    else if (strcmp(out, "string") == 0)
        strcpy(out, "str");
    else if (strcmp(out, "boolean") == 0)
        strcpy(out, "bool");
    else if (strcmp(out, "null") == 0 || strcmp(out, "nil") == 0 || strcmp(out, "void") == 0)
        strcpy(out, "none");
}

static int tc_is_known_type(Compiler *c, const char *t) {
    return strcmp(t, "int") == 0 || strcmp(t, "float") == 0 ||
           strcmp(t, "str") == 0 || strcmp(t, "bool") == 0 ||
           strcmp(t, "none") == 0 || strcmp(t, "list") == 0 ||
           strcmp(t, "map") == 0 || find_struct(c, t, strlen(t)) >= 0;
}

static int tc_compatible(const char *expected, const char *actual) {
    if (!expected[0] || !actual[0]) return 1;
    if (strcmp(expected, "any") == 0 || strcmp(actual, "any") == 0) return 1;
    if (strcmp(expected, actual) == 0) return 1;
    if (strcmp(expected, "float") == 0 && strcmp(actual, "int") == 0) return 1;
    return 0;
}

static void tc_infer_expr(Compiler *c, const char *expr, char out[32]) {
    out[0] = '\0';
    if (!expr) return;
    char buf[512];
    snprintf(buf, sizeof(buf), "%s", expr);
    char *t = (char *)trim(buf);
    size_t n = strlen(t);
    while (n > 0 && isspace((unsigned char)t[n - 1])) t[--n] = '\0';
    if (n == 0) return;

    if (strcmp(t, "true") == 0 || strcmp(t, "false") == 0) { strcpy(out, "bool"); return; }
    if (strcmp(t, "none") == 0 || strcmp(t, "null") == 0 || strcmp(t, "nil") == 0) { strcpy(out, "none"); return; }
    if ((t[0] == '"' && t[n - 1] == '"') || (t[0] == '\'' && t[n - 1] == '\'')) {
        /* Make sure opening quote matches closing quote with no middle unescaped close */
        char q = t[0];
        size_t i = 1;
        while (i < n) {
            if (t[i] == '\\' && i + 1 < n) { i += 2; continue; }
            if (t[i] == q) break;
            i++;
        }
        if (i == n - 1) { strcpy(out, "str"); return; }
    }
    if (t[0] == '[' && t[n - 1] == ']') {
        int d = 0; char q = 0; size_t i;
        for (i = 0; i < n; ++i) {
            if (q) { if (t[i] == '\\' && i + 1 < n) i++; else if (t[i] == q) q = 0; continue; }
            if (t[i] == '"' || t[i] == '\'') q = t[i];
            else if (t[i] == '[') d++;
            else if (t[i] == ']') { d--; if (d == 0) break; }
        }
        if (i == n - 1) { strcpy(out, "list"); return; }
    }
    if (t[0] == '{' && t[n - 1] == '}') {
        int d = 0; char q = 0; size_t i;
        for (i = 0; i < n; ++i) {
            if (q) { if (t[i] == '\\' && i + 1 < n) i++; else if (t[i] == q) q = 0; continue; }
            if (t[i] == '"' || t[i] == '\'') q = t[i];
            else if (t[i] == '{') d++;
            else if (t[i] == '}') { d--; if (d == 0) break; }
        }
        if (i == n - 1) { strcpy(out, "map"); return; }
    }
    /* Pure numeric literal (optional leading -) */
    {
        size_t p = (t[0] == '-' && n > 1) ? 1 : 0;
        int digits = 0, is_flt = 0, ok = 1;
        for (; p < n; ++p) {
            if (isdigit((unsigned char)t[p])) digits++;
            else if ((t[p] == '.' || t[p] == 'e' || t[p] == 'E') && digits > 0) is_flt = 1;
            else { ok = 0; break; }
        }
        if (ok && digits > 0) { strcpy(out, is_flt ? "float" : "int"); return; }
    }
    /* Simple variable lookup */
    int is_ident = (isalpha((unsigned char)t[0]) || t[0] == '_');
    for (size_t i = 1; is_ident && i < n; ++i)
        if (!isalnum((unsigned char)t[i]) && t[i] != '_') is_ident = 0;
    if (is_ident) {
        int slot = scope_find(c->scope, t, n);
        if (slot < 0 && c->scope != &c->globals) slot = scope_find(&c->globals, t, n);
        if (slot >= 0 && c->scope && slot < c->scope->len && scope_find(c->scope, t, n) >= 0) {
            if (c->scope->var_type[slot][0]) { strcpy(out, c->scope->var_type[slot]); return; }
            if (c->scope->struct_id[slot] >= 0) {
                snprintf(out, 32, "%s", c->structs[c->scope->struct_id[slot]].name);
                return;
            }
        }
        return;
    }
    /* Simple struct constructor / annotated function call */
    char *lp = strchr(t, '(');
    if (lp && t[n - 1] == ')') {
        size_t fnlen = (size_t)(lp - t);
        int ok_name = fnlen > 0 && (isalpha((unsigned char)t[0]) || t[0] == '_');
        for (size_t i = 1; ok_name && i < fnlen; ++i)
            if (!isalnum((unsigned char)t[i]) && t[i] != '_') ok_name = 0;
        if (ok_name) {
            int sid = find_struct(c, t, fnlen);
            if (sid >= 0) { snprintf(out, 32, "%s", c->structs[sid].name); return; }
            Function *fn = find_function(c, t, fnlen);
            /* Native compiler stores "void" when no return annotation was written. */
            if (fn && fn->ret_type[0] && strcmp(fn->ret_type, "void") != 0)
                tc_norm(fn->ret_type, out);
        }
    }
}

static int typecheck_assign(Compiler *c, const char *decl_type, const char *expr, char out_type[32]) {
    char norm_decl[32], inferred[32];
    tc_norm(decl_type, norm_decl);
    tc_infer_expr(c, expr, inferred);
    if (norm_decl[0] && tc_is_known_type(c, norm_decl) && inferred[0] && !tc_compatible(norm_decl, inferred)) {
        char msg[160];
        snprintf(msg, sizeof(msg), "type mismatch: expected '%s', got '%s'", norm_decl, inferred);
        set_error(c, msg);
        return 0;
    }
    if (out_type) strcpy(out_type, norm_decl[0] ? norm_decl : inferred);
    return 1;
}

static int typecheck_return(Compiler *c, const char *expr) {
    if (!c->current_func || !c->current_func->ret_type[0]) return 1;
    char norm_ret[32], inferred[32];
    tc_norm(c->current_func->ret_type, norm_ret);
    if (!norm_ret[0] || strcmp(norm_ret, "none") == 0) return 1;
    if (!tc_is_known_type(c, norm_ret)) return 1;
    tc_infer_expr(c, expr, inferred);
    if (inferred[0] && !tc_compatible(norm_ret, inferred)) {
        char msg[160];
        snprintf(msg, sizeof(msg), "return type mismatch: expected '%s', got '%s'", norm_ret, inferred);
        set_error(c, msg);
        return 0;
    }
    return 1;
}
