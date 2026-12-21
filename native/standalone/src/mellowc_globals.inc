/* Top-level constant folding and global variable pre-scanning.
 * Enables `const FLAG = 1 << 0` and top-level `let` variables to be read
 * cleanly inside `fn` bodies without slot collisions or `redeclare as const`
 * errors. */

typedef struct {
    const char *p;
    Compiler *c;
    int ok;
} ConstEval;

static void ce_skip(ConstEval *e) {
    while (*e->p && isspace((unsigned char)*e->p)) e->p++;
}

static int64_t ce_parse_or(ConstEval *e);

static int64_t ce_parse_primary(ConstEval *e) {
    ce_skip(e);
    if (*e->p == '(') {
        e->p++;
        int64_t v = ce_parse_or(e);
        ce_skip(e);
        if (*e->p == ')') e->p++;
        else e->ok = 0;
        return v;
    }
    if (*e->p == '-') { e->p++; return -ce_parse_primary(e); }
    if (*e->p == '+') { e->p++; return ce_parse_primary(e); }
    if (*e->p == '~') { e->p++; return ~ce_parse_primary(e); }
    if (isdigit((unsigned char)*e->p)) {
        char *endp = NULL;
        long long v = strtoll(e->p, &endp, 0);
        if (!endp || endp == e->p || *endp == '.' || *endp == 'e' || *endp == 'E') {
            e->ok = 0;
            return 0;
        }
        e->p = endp;
        return (int64_t)v;
    }
    if (isalpha((unsigned char)*e->p) || *e->p == '_') {
        const char *s = e->p;
        while (isalnum((unsigned char)*e->p) || *e->p == '_' || *e->p == '.') e->p++;
        size_t n = (size_t)(e->p - s);
        int64_t ev = 0;
        if (find_enum_value(e->c, s, n, &ev)) return ev;
        for (int i = 0; i < e->c->top_const_count; ++i) {
            if (strlen(e->c->top_consts[i].name) == n &&
                memcmp(e->c->top_consts[i].name, s, n) == 0 &&
                e->c->top_consts[i].value.tag == MVAL_I64) {
                return e->c->top_consts[i].value.as.i64;
            }
        }
        if (n == 4 && memcmp(s, "true", 4) == 0) return 1;
        if (n == 5 && memcmp(s, "false", 5) == 0) return 0;
    }
    e->ok = 0;
    return 0;
}

static int64_t ce_parse_mul(ConstEval *e) {
    int64_t v = ce_parse_primary(e);
    for (;;) {
        ce_skip(e);
        if (*e->p == '*') { e->p++; v *= ce_parse_primary(e); }
        else if (*e->p == '/') {
            e->p++;
            int64_t r = ce_parse_primary(e);
            if (r == 0) { e->ok = 0; return 0; }
            v /= r;
        } else if (*e->p == '%') {
            e->p++;
            int64_t r = ce_parse_primary(e);
            if (r == 0) { e->ok = 0; return 0; }
            v %= r;
        } else break;
    }
    return v;
}

static int64_t ce_parse_add(ConstEval *e) {
    int64_t v = ce_parse_mul(e);
    for (;;) {
        ce_skip(e);
        if (*e->p == '+') { e->p++; v += ce_parse_mul(e); }
        else if (*e->p == '-') { e->p++; v -= ce_parse_mul(e); }
        else break;
    }
    return v;
}

static int64_t ce_parse_shift(ConstEval *e) {
    int64_t v = ce_parse_add(e);
    for (;;) {
        ce_skip(e);
        if (e->p[0] == '<' && e->p[1] == '<') {
            e->p += 2;
            int64_t r = ce_parse_add(e);
            if (r < 0 || r >= 64) { e->ok = 0; return 0; }
            v = (int64_t)((uint64_t)v << (uint64_t)r);
        } else if (e->p[0] == '>' && e->p[1] == '>') {
            e->p += 2;
            int64_t r = ce_parse_add(e);
            if (r < 0 || r >= 64) { e->ok = 0; return 0; }
            v >>= (uint64_t)r;
        } else break;
    }
    return v;
}

static int64_t ce_parse_and(ConstEval *e) {
    int64_t v = ce_parse_shift(e);
    for (;;) {
        ce_skip(e);
        if (*e->p == '&') { e->p++; v &= ce_parse_shift(e); }
        else break;
    }
    return v;
}

static int64_t ce_parse_xor(ConstEval *e) {
    int64_t v = ce_parse_and(e);
    for (;;) {
        ce_skip(e);
        if (*e->p == '^') { e->p++; v ^= ce_parse_and(e); }
        else break;
    }
    return v;
}

static int64_t ce_parse_or(ConstEval *e) {
    int64_t v = ce_parse_xor(e);
    for (;;) {
        ce_skip(e);
        if (*e->p == '|') { e->p++; v |= ce_parse_xor(e); }
        else break;
    }
    return v;
}

static int eval_top_const_expr(Compiler *c, const char *expr, MValue *out) {
    if (!expr || !*expr) return 0;
    if (strcmp(expr, "true") == 0) { *out = mval_bool(1); return 1; }
    if (strcmp(expr, "false") == 0) { *out = mval_bool(0); return 1; }
    if (strcmp(expr, "none") == 0 || strcmp(expr, "nil") == 0 || strcmp(expr, "null") == 0) {
        *out = mval_none();
        return 1;
    }
    size_t len = strlen(expr);
    if (len >= 2 && (expr[0] == '"' || expr[0] == '\'') && expr[len - 1] == expr[0]) {
        char q = expr[0];
        size_t k = 1;
        while (k < len) {
            if (expr[k] == '\\' && k + 1 < len) { k += 2; continue; }
            if (expr[k] == q) break;
            k++;
        }
        if (k == len - 1) {
            *out = owned_unescaped_string(expr + 1, len - 2);
            return 1;
        }
    }
    /* Check pure float literal (optional leading '-') */
    {
        size_t start = (expr[0] == '-') ? 1 : 0;
        if (isdigit((unsigned char)expr[start]) && (strchr(expr, '.') || strchr(expr, 'e') || strchr(expr, 'E'))) {
            char *endp = NULL;
            double dv = strtod(expr, &endp);
            if (endp && *trim(endp) == '\0') {
                *out = mval_f64(dv);
                return 1;
            }
        }
    }
    ConstEval e = {expr, c, 1};
    int64_t iv = ce_parse_or(&e);
    ce_skip(&e);
    if (e.ok && *e.p == '\0') {
        *out = mval_i64(iv);
        return 1;
    }
    return 0;
}

int find_top_const(Compiler *c, const char *name, size_t len, MValue *out, int *out_slot) {
    for (int i = 0; i < c->top_const_count; ++i) {
        if (strlen(c->top_consts[i].name) == len && memcmp(c->top_consts[i].name, name, len) == 0) {
            if (out) *out = c->top_consts[i].value;
            if (out_slot) *out_slot = c->top_consts[i].const_slot;
            return i;
        }
    }
    return -1;
}

static int scan_top_level_globals_and_consts(Compiler *c) {
    for (int i = 0; i < c->line_count; ++i) {
        if (c->lines[i].indent != 0) continue;
        char buf[512];
        snprintf(buf, sizeof(buf), "%s", c->lines[i].text);
        strip_inline_comment(buf);
        char *t = (char *)trim(buf);
        if (!*t) continue;
        int is_const = starts(t, "const ");
        int is_decl = is_const || starts(t, "let ") || starts(t, "var ") ||
                      starts(t, "keep ") || starts(t, "local ");
        if (!is_decl) continue;
        char *rest = is_const ? (char *)trim(t + 6) :
                     starts(t, "local ") ? (char *)trim(t + 6) :
                     starts(t, "keep ") ? (char *)trim(t + 5) : (char *)trim(t + 4);
        int eq = find_assignment(rest);
        if (eq <= 0) continue;
        char name[128];
        size_t n = (size_t)eq;
        while (n && isspace((unsigned char)rest[n - 1])) n--;
        if (n == 0 || n >= sizeof(name)) continue;
        /* Ignore compound assignments or parallel destructuring for pre-scan. */
        char last = rest[n - 1];
        if (last == '+' || last == '-' || last == '*' || last == '/' || last == '%' ||
            last == '&' || last == '|' || last == '^' || last == '<' || last == '>') continue;
        snprintf(name, sizeof(name), "%.*s", (int)n, rest);
        if (strchr(name, ',') || strchr(name, '[') || strchr(name, '.')) continue;
        char *colon = strchr(name, ':');
        if (colon) {
            *colon = '\0';
            size_t nl = strlen(name);
            while (nl && isspace((unsigned char)name[nl - 1])) name[--nl] = '\0';
        }
        if (!ident_len_at(name) || (size_t)ident_len_at(name) != strlen(name)) continue;
        if (is_const && c->top_const_count < 64 && find_top_const(c, name, strlen(name), NULL, NULL) < 0) {
            char *rhs = (char *)trim(rest + eq + 1);
            size_t rl = strlen(rhs);
            while (rl && isspace((unsigned char)rhs[rl - 1])) rhs[--rl] = '\0';
            MValue val = mval_none();
            if (eval_top_const_expr(c, rhs, &val)) {
                TopConst *tc = &c->top_consts[c->top_const_count++];
                snprintf(tc->name, sizeof(tc->name), "%s", name);
                tc->value = val;
                tc->const_slot = add_const(c, val);
                continue;
            }
        }
        if (!is_const) {
            scope_slot(&c->globals, name, strlen(name), 1);
        }
    }
    return 1;
}
