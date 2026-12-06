/* Inline lambda compiler: `lambda x, y: expr`, `fn(x): expr`, `skill(x): expr`. */

int compile_inline_lambda(Compiler *c, const char *params_src, const char *body_src) {
    char pbuf[256];
    snprintf(pbuf, sizeof(pbuf), "%s", params_src);
    char *pt = (char *)trim(pbuf);
    size_t plen = strlen(pt);
    while (plen && isspace((unsigned char)pt[plen - 1])) pt[--plen] = '\0';
    if (plen >= 2 && pt[0] == '(' && pt[plen - 1] == ')') {
        pt[plen - 1] = '\0';
        pt = (char *)trim(pt + 1);
        plen = strlen(pt);
        while (plen && isspace((unsigned char)pt[plen - 1])) pt[--plen] = '\0';
    }

    char params[16][64];
    int arity = 0;
    if (*pt) {
        char *cur = pt;
        while (*cur) {
            char *cm = strchr(cur, ',');
            if (cm) *cm = '\0';
            char *p = (char *)trim(cur);
            char *colon = strchr(p, ':');
            if (colon) *colon = '\0';
            size_t l = strlen(p);
            while (l && isspace((unsigned char)p[l - 1])) p[--l] = '\0';
            if (l > 0) {
                if (arity >= 16) { set_error(c, "lambda has more than 16 parameters"); return 0; }
                snprintf(params[arity++], 64, "%s", p);
            }
            if (!cm) break;
            cur = cm + 1;
        }
    }

    int jump_over = emit(c, MOP_JUMP, 0, 0, 0);
    if (jump_over < 0) return 0;
    uint32_t fn_addr = (uint32_t)c->code_len;

    Scope local;
    memset(&local, 0, sizeof(local));
    for (int i = 0; i < arity; ++i) {
        if (scope_slot(&local, params[i], strlen(params[i]), 1) < 0) {
            set_error(c, "too many lambda locals");
            return 0;
        }
    }
    Scope *saved_scope = c->scope;
    c->scope = &local;
    int ok = compile_expr(c, body_src) && emit(c, MOP_RETURN, 0, 0, 0) >= 0;
    c->scope = saved_scope;
    if (!ok) return 0;

    c->code[jump_over].a = (int32_t)c->code_len;
    int ci = add_const(c, mval_func(fn_addr, (uint16_t)arity, (uint16_t)local.len, 0));
    return ci >= 0 && emit(c, MOP_PUSH_CONST, ci, 0, 0) >= 0;
}

int try_compile_lambda_expr(Compiler *c, const char *text, int *handled) {
    *handled = 0;
    char buf[1024];
    snprintf(buf, sizeof(buf), "%s", text);
    char *t = (char *)trim(buf);
    const char *rest = NULL;
    if (starts(t, "lambda ") || starts(t, "lambda:")) {
        rest = t + 6;
    } else if (starts(t, "fn(")) {
        rest = t + 2;
    } else if (starts(t, "skill(")) {
        rest = t + 5;
    } else {
        return 1;
    }

    /* Find top-level ':' separating parameter list from body expression. */
    int depth = 0;
    const char *colon = NULL;
    for (const char *p = rest; *p; ++p) {
        if (*p == '(') depth++;
        else if (*p == ')' && depth > 0) depth--;
        else if (*p == ':' && depth == 0) { colon = p; break; }
    }
    if (!colon) return 1;

    char params_src[256];
    snprintf(params_src, sizeof(params_src), "%.*s", (int)(colon - rest), rest);
    const char *body_src = trim((char *)(colon + 1));
    if (!*body_src) { set_error(c, "empty lambda body"); return 0; }
    if (!compile_inline_lambda(c, params_src, body_src)) return 0;
    *handled = 1;
    return 1;
}
