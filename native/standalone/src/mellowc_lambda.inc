/* Inline lambda & lexical closure compiler: `lambda x, y: expr`, `fn(x): expr`.
 * Captures free variables from enclosing non-global scopes by value using
 * `MOP_BUILD_CLOSURE`, while keeping stateless lambdas zero-overhead constants. */

static int lam_is_keyword(const char *s, size_t n) {
    static const char *kws[] = {
        "and", "or", "not", "in", "if", "else", "true", "false",
        "none", "nil", "null", "fn", "lambda", "skill", NULL
    };
    for (int i = 0; kws[i]; ++i) {
        if (strlen(kws[i]) == n && memcmp(kws[i], s, n) == 0) return 1;
    }
    return 0;
}

static int lam_in_list(char names[32][64], int count, const char *s, size_t n) {
    for (int i = 0; i < count; ++i) {
        if (strlen(names[i]) == n && memcmp(names[i], s, n) == 0) return 1;
    }
    return 0;
}

static void lam_collect_captures(Compiler *c, Scope *saved_scope,
                                 char params[16][64], int arity,
                                 const char *body_src,
                                 char cap_names[32][64], int cap_outer_slots[32],
                                 int *cap_count) {
    *cap_count = 0;
    if (!saved_scope || saved_scope == &c->globals || !body_src) return;
    char quote = 0;
    const char *p = body_src;
    while (*p) {
        if (quote) {
            if (*p == '\\' && p[1]) { p += 2; continue; }
            if (*p == quote) quote = 0;
            p++;
            continue;
        }
        if (*p == '"' || *p == '\'') { quote = *p++; continue; }
        if (*p == '#') break;
        if (isalpha((unsigned char)*p) || *p == '_') {
            int after_dot = (p > body_src && p[-1] == '.');
            const char *s = p;
            while (isalnum((unsigned char)*p) || *p == '_') p++;
            size_t n = (size_t)(p - s);
            if (after_dot || n >= 64 || lam_is_keyword(s, n)) continue;
            if (lam_in_list(params, arity, s, n)) continue;
            if (lam_in_list(cap_names, *cap_count, s, n)) continue;
            if (find_top_const(c, s, n, NULL, NULL) >= 0) continue;
            int outer = scope_find(saved_scope, s, n);
            if (outer >= 0 && *cap_count < 32) {
                snprintf(cap_names[*cap_count], 64, "%.*s", (int)n, s);
                cap_outer_slots[*cap_count] = outer;
                (*cap_count)++;
            }
            continue;
        }
        p++;
    }
}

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

    Scope *saved_scope = c->scope;
    char cap_names[32][64];
    int cap_outer_slots[32];
    int cap_count = 0;
    lam_collect_captures(c, saved_scope, params, arity, body_src,
                         cap_names, cap_outer_slots, &cap_count);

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
    for (int i = 0; i < cap_count; ++i) {
        if (scope_slot(&local, cap_names[i], strlen(cap_names[i]), 1) < 0) {
            set_error(c, "too many lambda captures");
            return 0;
        }
    }
    c->scope = &local;
    int ok = compile_expr(c, body_src) && emit(c, MOP_RETURN, 0, 0, 0) >= 0;
    c->scope = saved_scope;
    if (!ok) return 0;

    c->code[jump_over].a = (int32_t)c->code_len;
    int ci = add_const(c, mval_func(fn_addr, (uint16_t)arity, (uint16_t)local.len, 0));
    if (ci < 0) return 0;
    if (cap_count == 0) {
        return emit(c, MOP_PUSH_CONST, ci, 0, 0) >= 0;
    }
    for (int i = 0; i < cap_count; ++i) {
        if (emit(c, MOP_LOAD_LOCAL, cap_outer_slots[i], 0, 0) < 0) return 0;
    }
    return emit(c, MOP_BUILD_CLOSURE, ci, cap_count, 0) >= 0;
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
