/* AI Compact Mode decoder: `@mai1` compact brace dialect -> Human Clean `end`.
 * Automatically invoked when compiling `.mai` files or sources starting with
 * `@mai1`, and directly exposed through `mellow fmt --to-human`. */

int mellow_is_ai_source(const char *src, const char *path) {
    if (path) {
        size_t plen = strlen(path);
        if (plen >= 4 && strcmp(path + plen - 4, ".mai") == 0) return 1;
    }
    if (!src) return 0;
    while (*src == ' ' || *src == '\t' || *src == '\r' || *src == '\n') src++;
    return strncmp(src, "@mai1", 5) == 0 &&
           (src[5] == '\0' || src[5] == '\n' || src[5] == '\r' || src[5] == ' ' || src[5] == ';');
}

static void ai_expand_type_word(const char *in, size_t n, const char **rep, size_t *rlen) {
    static const struct { const char *short_t; const char *full; } kTypes[] = {
        {"i", "int"}, {"f", "float"}, {"s", "str"}, {"b", "bool"},
        {"n", "none"}, {"a", "any"}, {"ls", "list"}, {"mp", "map"},
        {NULL, NULL}
    };
    for (int i = 0; kTypes[i].short_t; ++i) {
        if (strlen(kTypes[i].short_t) == n && memcmp(kTypes[i].short_t, in, n) == 0) {
            *rep = kTypes[i].full;
            *rlen = strlen(kTypes[i].full);
            return;
        }
    }
    *rep = in;
    *rlen = n;
}

static void ai_expand_types(const char *in, char *out, size_t cap) {
    char quote = 0;
    int map_or_idx = 0;
    size_t w = 0;
    for (size_t i = 0; in[i] && w + 16 < cap; ) {
        char ch = in[i];
        if (quote) {
            out[w++] = ch;
            if (ch == '\\' && in[i + 1]) { out[w++] = in[i + 1]; i += 2; continue; }
            if (ch == quote) quote = 0;
            i++;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; out[w++] = ch; i++; continue; }
        if (ch == '{' || ch == '[') { map_or_idx++; out[w++] = ch; i++; continue; }
        if ((ch == '}' || ch == ']') && map_or_idx > 0) { map_or_idx--; out[w++] = ch; i++; continue; }
        int is_arrow = (ch == '-' && in[i + 1] == '>');
        if (map_or_idx == 0 && (is_arrow || (ch == ':' && !ai_is_lambda_colon(in, i)))) {
            if (is_arrow) {
                if (w > 0 && out[w - 1] != ' ') out[w++] = ' ';
                out[w++] = '-'; out[w++] = '>'; out[w++] = ' '; i += 2;
            } else {
                out[w++] = ':'; i++;
            }
            size_t ws = i;
            while (in[i] == ' ' || in[i] == '\t') i++;
            if (isalpha((unsigned char)in[i]) || in[i] == '_') {
                size_t ts = i;
                while (isalnum((unsigned char)in[i]) || in[i] == '_') i++;
                size_t tl = i - ts;
                char next = in[i];
                const char *rep = in + ts;
                size_t rlen = tl;
                ai_expand_type_word(in + ts, tl, &rep, &rlen);
                if (rlen != tl && (next == '\0' || next == ',' || next == ')' ||
                                   next == '=' || next == ' ' || next == '{')) {
                    if (!is_arrow && w > 0 && out[w - 1] == ':') out[w++] = ' ';
                    if (w + rlen + 1 < cap) { memcpy(out + w, rep, rlen); w += rlen; }
                    continue;
                }
                i = ws;
            } else {
                i = ws;
            }
            continue;
        }
        out[w++] = ch;
        i++;
    }
    out[w] = '\0';
}

static void ai_expand_stmt(const char *stmt, int top_kind, char *out, size_t cap, int *out_push_kind) {
    *out_push_kind = 0;
    while (*stmt && isspace((unsigned char)*stmt)) stmt++;
    char expanded[1024];
    ai_expand_types(stmt, expanded, sizeof(expanded));
    size_t len = strlen(expanded);
    while (len > 0 && isspace((unsigned char)expanded[len - 1])) expanded[--len] = '\0';

    if (strncmp(expanded, "EF ", 3) == 0) {
        snprintf(out, cap, "export function %s", expanded + 3); *out_push_kind = 1;
    } else if (strncmp(expanded, "F ", 2) == 0) {
        snprintf(out, cap, "function %s", expanded + 2); *out_push_kind = 1;
    } else if (strncmp(expanded, "S ", 2) == 0) {
        snprintf(out, cap, "struct %s", expanded + 2); *out_push_kind = 1;
    } else if (strncmp(expanded, "E ", 2) == 0) {
        snprintf(out, cap, "enum %s", expanded + 2); *out_push_kind = 1;
    } else if (strncmp(expanded, "W ", 2) == 0) {
        snprintf(out, cap, "while %s", expanded + 2); *out_push_kind = 1;
    } else if (strncmp(expanded, "M ", 2) == 0) {
        snprintf(out, cap, "match %s", expanded + 2); *out_push_kind = 2;
    } else if (strcmp(expanded, "T") == 0) {
        snprintf(out, cap, "try"); *out_push_kind = 5;
    } else if (strcmp(expanded, "K") == 0) {
        snprintf(out, cap, "catch");
    } else if (strncmp(expanded, "K ", 2) == 0) {
        snprintf(out, cap, "catch %s", expanded + 2);
    } else if (strcmp(expanded, "Z") == 0) {
        snprintf(out, cap, "finally");
    } else if (expanded[0] == '?') {
        const char *r = expanded + 1; while (*r == ' ') r++;
        snprintf(out, cap, "if %s", r); *out_push_kind = 4;
    } else if (expanded[0] == '|') {
        const char *r = expanded + 1; while (*r == ' ') r++;
        snprintf(out, cap, "elif %s", r);
    } else if (strcmp(expanded, ":") == 0) {
        snprintf(out, cap, "else");
    } else if (expanded[0] == '@') {
        const char *r = expanded + 1; while (*r == ' ') r++;
        snprintf(out, cap, "for %s", r); *out_push_kind = 1;
    } else if (expanded[0] == '=' && (top_kind == 2 || top_kind == 3) && expanded[1] != '=') {
        const char *r = expanded + 1; while (*r == ' ') r++;
        snprintf(out, cap, "case %s", r); *out_push_kind = 3;
    } else if (strncmp(expanded, "L ", 2) == 0) {
        snprintf(out, cap, "let %s", expanded + 2);
    } else if (strncmp(expanded, "C ", 2) == 0) {
        snprintf(out, cap, "const %s", expanded + 2);
    } else if (strcmp(expanded, "R") == 0) {
        snprintf(out, cap, "return");
    } else if (strncmp(expanded, "R ", 2) == 0) {
        snprintf(out, cap, "return %s", expanded + 2);
    } else if (strncmp(expanded, "! ", 2) == 0) {
        snprintf(out, cap, "raise %s", expanded + 2);
    } else if (strcmp(expanded, "B") == 0) {
        snprintf(out, cap, "break");
    } else if (strcmp(expanded, "N") == 0) {
        snprintf(out, cap, "continue");
    } else if (expanded[0] == 'P' && expanded[1] == '(') {
        snprintf(out, cap, "print%s", expanded + 1);
    } else {
        snprintf(out, cap, "%s", expanded);
    }
}

static int ai_flush_stmt(FmtBuf *raw, char *stmt, int *stmt_len, int *stack, int *sp, int open_brace) {
    stmt[*stmt_len] = '\0';
    *stmt_len = 0;
    const char *t = stmt;
    while (*t && isspace((unsigned char)*t)) t++;
    if (!*t) return 1;
    int top_k = *sp > 0 ? stack[*sp - 1] : 0;
    int push_k = 0;
    char line[1152];
    ai_expand_stmt(t, top_k, line, sizeof(line), &push_k);
    if (!fb_putn(raw, line, strlen(line)) || !fb_putc(raw, '\n')) return 0;
    if (open_brace && push_k > 0 && *sp < 64) stack[(*sp)++] = push_k;
    return 1;
}

static int ai_is_block_open_stmt(const char *s, int len, int top_k) {
    int i = 0;
    while (i < len && isspace((unsigned char)s[i])) i++;
    if (i >= len) return 0;
    const char *t = s + i;
    int r = len - i;
    if ((r >= 3 && memcmp(t, "EF ", 3) == 0) || (r >= 2 && memcmp(t, "F ", 2) == 0) ||
        (r >= 2 && memcmp(t, "S ", 2) == 0) || (r >= 2 && memcmp(t, "E ", 2) == 0) ||
        (r >= 2 && memcmp(t, "W ", 2) == 0) || (r >= 2 && memcmp(t, "M ", 2) == 0) ||
        (r == 1 && (t[0] == 'T' || t[0] == 'K' || t[0] == 'Z' || t[0] == ':')) ||
        (r >= 2 && memcmp(t, "K ", 2) == 0) ||
        t[0] == '?' || t[0] == '|' || t[0] == '@' ||
        (t[0] == '=' && (top_k == 2 || top_k == 3) && (r < 2 || t[1] != '='))) return 1;
    return 0;
}

int mellow_decode_ai_source(const char *ai_src, char **out_text, size_t *out_len) {
    if (!ai_src || !out_text) return 0;
    const char *p = ai_src;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (strncmp(p, "@mai1", 5) == 0) {
        p += 5;
        if (*p == '\r') p++;
        if (*p == '\n' || *p == ';') p++;
    }

    FmtBuf raw = {0};
    char stmt[1024];
    int slen = 0, stack[64], sp = 0, expr_depth = 0;
    char quote = 0;

    for (; *p; ++p) {
        char ch = *p;
        if (quote) {
            if (slen + 2 < (int)sizeof(stmt)) stmt[slen++] = ch;
            if (ch == '\\' && p[1]) {
                p++;
                if (slen + 1 < (int)sizeof(stmt)) stmt[slen++] = *p;
            } else if (ch == quote) {
                quote = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            if (slen + 1 < (int)sizeof(stmt)) stmt[slen++] = ch;
            continue;
        }
        if (ch == '#' && expr_depth == 0) {
            if (!ai_flush_stmt(&raw, stmt, &slen, stack, &sp, 0)) goto fail;
            while (*p && *p != '\n' && *p != '\r') {
                if (!fb_putc(&raw, *p++)) goto fail;
            }
            if (!fb_putc(&raw, '\n')) goto fail;
            if (*p == '\r' && p[1] == '\n') p++;
            if (!*p) break;
            continue;
        }
        if (ch == '(' || ch == '[') {
            expr_depth++;
            if (slen + 1 < (int)sizeof(stmt)) stmt[slen++] = ch;
            continue;
        }
        if ((ch == ')' || ch == ']') && expr_depth > 0) {
            expr_depth--;
            if (slen + 1 < (int)sizeof(stmt)) stmt[slen++] = ch;
            continue;
        }
        if (ch == '{') {
            int top_k = sp > 0 ? stack[sp - 1] : 0;
            if (expr_depth == 0 && ai_is_block_open_stmt(stmt, slen, top_k)) {
                if (!ai_flush_stmt(&raw, stmt, &slen, stack, &sp, 1)) goto fail;
                continue;
            }
            expr_depth++;
            if (slen + 1 < (int)sizeof(stmt)) stmt[slen++] = ch;
            continue;
        }
        if (ch == '}') {
            if (expr_depth > 0) {
                expr_depth--;
                if (slen + 1 < (int)sizeof(stmt)) stmt[slen++] = ch;
                continue;
            }
            if (!ai_flush_stmt(&raw, stmt, &slen, stack, &sp, 0)) goto fail;
            const char *nx = p + 1;
            while (*nx == ' ' || *nx == '\t') nx++;
            int is_cont = (*nx == '|' || *nx == ':' || *nx == 'K' || *nx == 'Z');
            if (sp > 0 && stack[sp - 1] == 3) {
                sp--;
                if (*nx != '=') {
                    /* Let enclosing match handle its own 'end' on the next '}'. */
                    if (is_cont) {
                        /* else inside match stays open until matching '}' */
                    }
                }
            } else if (!is_cont) {
                if (sp > 0) sp--;
                if (!fb_putn(&raw, "end\n", 4)) goto fail;
            }
            continue;
        }
        if ((ch == ';' || ch == '\n') && expr_depth == 0) {
            if (!ai_flush_stmt(&raw, stmt, &slen, stack, &sp, 0)) goto fail;
            continue;
        }
        if (ch == '\r') continue;
        if (slen + 1 < (int)sizeof(stmt)) stmt[slen++] = ch;
    }
    if (!ai_flush_stmt(&raw, stmt, &slen, stack, &sp, 0)) goto fail;

    int ok = mellow_format_source(raw.data ? raw.data : "", out_text, out_len);
    free(raw.data);
    return ok;
fail:
    free(raw.data);
    return 0;
}
