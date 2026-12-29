/* LSP Tier-2 navigation (`textDocument/hover` and `textDocument/definition`)
 * for both Human Clean `end` (`.mellow`) and AI Compact Mode (`.mai`). */

static const char *lsp_get_doc(const char *uri);

static int lsp_get_position(const char *json, int *out_line, int *out_char) {
    const char *pos = lsp_find_key(json, "position");
    if (!pos) return 0;
    const char *ln = lsp_find_key(pos, "line");
    const char *ch = lsp_find_key(pos, "character");
    if (!ln || !ch) return 0;
    *out_line = atoi(ln);
    *out_char = atoi(ch);
    return 1;
}

static int lsp_word_at(const char *text, int line0, int char0, char *out, size_t cap) {
    if (!text || line0 < 0 || char0 < 0 || cap < 2) return 0;
    int cur = 0;
    const char *p = text;
    while (*p && cur < line0) {
        if (*p == '\n') cur++;
        p++;
    }
    if (cur != line0) return 0;
    const char *le = p;
    while (*le && *le != '\n' && *le != '\r') le++;
    size_t llen = (size_t)(le - p);
    size_t idx = (size_t)char0;
    if (idx > llen) idx = llen;
    if (idx == llen || !(isalnum((unsigned char)p[idx]) || p[idx] == '_')) {
        if (idx > 0 && (isalnum((unsigned char)p[idx - 1]) || p[idx - 1] == '_')) idx--;
        else return 0;
    }
    size_t ws = idx, we = idx;
    while (ws > 0 && (isalnum((unsigned char)p[ws - 1]) || p[ws - 1] == '_')) ws--;
    while (we < llen && (isalnum((unsigned char)p[we]) || p[we] == '_')) we++;
    size_t n = we - ws;
    if (!n || n >= cap) return 0;
    memcpy(out, p + ws, n);
    out[n] = '\0';
    return 1;
}

static int lsp_match_decl_prefix(const char *s, int is_ai, const char **out_kind, int *out_kw_len) {
    static const struct { const char *kw; const char *kind; int ai_only; } kPfx[] = {
        {"export function ", "export function", 0}, {"export fn ", "export fn", 0},
        {"function ", "function", 0}, {"fn ", "fn", 0}, {"def ", "function", 0},
        {"struct ", "struct", 0}, {"enum ", "enum", 0},
        {"const ", "const", 0}, {"let ", "let", 0},
        {"EF ", "export fn", 1}, {"F ", "function", 1},
        {"S ", "struct", 1}, {"E ", "enum", 1},
        {"C ", "const", 1}, {"L ", "let", 1},
        {NULL, NULL, 0}
    };
    for (int i = 0; kPfx[i].kw; ++i) {
        if (kPfx[i].ai_only && !is_ai) continue;
        size_t kl = strlen(kPfx[i].kw);
        if (strncmp(s, kPfx[i].kw, kl) == 0) {
            *out_kind = kPfx[i].kind;
            *out_kw_len = (int)kl;
            return 1;
        }
    }
    return 0;
}

/* Locate symbol declaration in `.mellow` or `.mai` (0-based line & col). */
static int lsp_find_symbol(const char *text, int is_ai, const char *word,
                           int *out_line, int *out_col, char *sig, size_t sig_cap) {
    if (!text || !word || !*word) return 0;
    size_t wlen = strlen(word);
    int ln = 0, col = 0, at_stmt = 1;
    char quote = 0;
    for (const char *p = text; *p; ) {
        char ch = *p;
        if (quote) {
            if (ch == '\\' && p[1]) { p += 2; col += 2; continue; }
            if (ch == quote) quote = 0;
            if (ch == '\n') { ln++; col = 0; at_stmt = 1; }
            else col++;
            p++;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; at_stmt = 0; p++; col++; continue; }
        if (ch == '#') {
            while (*p && *p != '\n') p++;
            continue;
        }
        if (ch == '\n') { ln++; col = 0; at_stmt = 1; p++; continue; }
        if (ch == '\r') { p++; continue; }
        if (is_ai && (ch == ';' || ch == '{' || ch == '}')) {
            at_stmt = 1; p++; col++; continue;
        }
        if (at_stmt && (ch == ' ' || ch == '\t')) { p++; col++; continue; }
        if (at_stmt) {
            at_stmt = 0;
            const char *kind = NULL;
            int kw_len = 0;
            if (lsp_match_decl_prefix(p, is_ai, &kind, &kw_len)) {
                const char *ns = p + kw_len;
                int ncol = col + kw_len;
                while (*ns == ' ' || *ns == '\t') { ns++; ncol++; }
                const char *ne = ns;
                while (isalnum((unsigned char)*ne) || *ne == '_') ne++;
                if ((size_t)(ne - ns) == wlen && memcmp(ns, word, wlen) == 0) {
                    *out_line = ln;
                    *out_col = ncol;
                    const char *se = ns;
                    while (*se && *se != '\n' && *se != '\r' && *se != '#') {
                        if (is_ai && (*se == '{' || *se == ';' || (*se == '=' && se[1] == '>'))) break;
                        se++;
                    }
                    while (se > ns && isspace((unsigned char)se[-1])) se--;
                    char raw_rest[256];
                    size_t rl = (size_t)(se - ns);
                    if (rl >= sizeof(raw_rest)) rl = sizeof(raw_rest) - 1;
                    memcpy(raw_rest, ns, rl);
                    raw_rest[rl] = '\0';
                    if (is_ai) {
                        FmtBuf exp = {0};
                        if (ai_rewrite_types_fb(raw_rest, 0, &exp) && exp.data) {
                            snprintf(sig, sig_cap, "%s %s", kind, exp.data);
                            free(exp.data);
                            return 1;
                        }
                        free(exp.data);
                    }
                    snprintf(sig, sig_cap, "%s %s", kind, raw_rest);
                    return 1;
                }
            }
        }
        p++;
        col++;
    }
    return 0;
}

static const char *lsp_builtin_doc(const char *word) {
    static const struct { const char *name; const char *doc; } kDocs[] = {
        {"map", "list.map(xs, fn(x): ...) -> list — Transform every element with callback `fn`."},
        {"filter", "list.filter(xs, fn(x): ...) -> list — Keep elements where `fn(x)` is truthy."},
        {"fold", "list.fold(xs, init, fn(acc, x): ...) -> any — Reduce list from `init` using `fn`."},
        {"reduce", "list.reduce(xs, init, fn(acc, x): ...) -> any — Alias of `fold(init, fn)`."},
        {"sum", "list.sum(xs[, start]) -> int | float — Sum numeric list elements."},
        {"push", "xs.push(item) -> list — Append `item` (mutates `xs` in standalone statements)."},
        {"pop", "xs.pop() -> any — Return the last element (or `none` if empty)."},
        {"sorted", "xs.sorted() -> list — Return a sorted copy of `xs`."},
        {"reversed", "xs.reversed() -> list — Return a reversed copy of `xs`."},
        {"contains", "xs.contains(val) -> bool — True when `val` occurs in list or string."},
        {"trim", "s.trim() -> str — Strip leading and trailing whitespace."},
        {"upper", "s.upper() -> str — Uppercase ASCII copy."},
        {"lower", "s.lower() -> str — Lowercase ASCII copy."},
        {"split", "s.split([sep]) -> list — Split string by separator."},
        {"join", "s.join(list) -> str — Join list items with `s`."},
        {"replace", "s.replace(old, new) -> str — Replace occurrences of `old` with `new`."},
        {"print", "print(values...) — Write space-separated values + newline to stdout."},
        {"len", "len(x) -> int — Length of list, string, or map."},
        {"range", "range([start,] stop[, step]) — Numeric sequence generator."},
        {"mai1", "@mai1 — MellowLang AI Compact Mode header directive."},
        {NULL, NULL}
    };
    for (int i = 0; kDocs[i].name; ++i)
        if (strcmp(kDocs[i].name, word) == 0) return kDocs[i].doc;
    return NULL;
}

static void lsp_send_null_result(const char *id) {
    char buf[128];
    int n = snprintf(buf, sizeof(buf), "{\"jsonrpc\":\"2.0\",\"id\":%s,\"result\":null}", id);
    lsp_write_frame(buf, (size_t)n);
}

static void lsp_send_definition(const char *id, const char *uri, const char *msg) {
    const char *text = uri ? lsp_get_doc(uri) : NULL;
    int line0 = 0, char0 = 0, def_ln = 0, def_col = 0;
    char word[128] = {0}, sig[320] = {0};
    if (!text || !lsp_get_position(msg, &line0, &char0) ||
        !lsp_word_at(text, line0, char0, word, sizeof(word)) ||
        !lsp_find_symbol(text, mellow_is_ai_source(text, uri), word, &def_ln, &def_col, sig, sizeof(sig))) {
        lsp_send_null_result(id);
        return;
    }
    FmtBuf b = {0};
    char rng[160];
    fb_puts(&b, "{\"jsonrpc\":\"2.0\",\"id\":");
    fb_puts(&b, id);
    fb_puts(&b, ",\"result\":{\"uri\":\"");
    json_escape_append(&b, uri);
    snprintf(rng, sizeof(rng),
             "\",\"range\":{\"start\":{\"line\":%d,\"character\":%d},\"end\":{\"line\":%d,\"character\":%d}}}}",
             def_ln, def_col, def_ln, def_col + (int)strlen(word));
    fb_puts(&b, rng);
    lsp_write_frame(b.data, b.len);
    free(b.data);
}

static void lsp_send_hover(const char *id, const char *uri, const char *msg) {
    const char *text = uri ? lsp_get_doc(uri) : NULL;
    int line0 = 0, char0 = 0, def_ln = 0, def_col = 0;
    char word[128] = {0}, sig[320] = {0}, md[512] = {0};
    if (!text || !lsp_get_position(msg, &line0, &char0) ||
        !lsp_word_at(text, line0, char0, word, sizeof(word))) {
        lsp_send_null_result(id);
        return;
    }
    if (lsp_find_symbol(text, mellow_is_ai_source(text, uri), word, &def_ln, &def_col, sig, sizeof(sig))) {
        snprintf(md, sizeof(md), "```mellow\n%s\n```\nDefined on line %d", sig, def_ln + 1);
    } else {
        const char *bdoc = lsp_builtin_doc(word);
        if (!bdoc) { lsp_send_null_result(id); return; }
        snprintf(md, sizeof(md), "`%s`", bdoc);
    }
    FmtBuf b = {0};
    fb_puts(&b, "{\"jsonrpc\":\"2.0\",\"id\":");
    fb_puts(&b, id);
    fb_puts(&b, ",\"result\":{\"contents\":{\"kind\":\"markdown\",\"value\":\"");
    json_escape_append(&b, md);
    fb_puts(&b, "\"}}}");
    lsp_write_frame(b.data, b.len);
    free(b.data);
}
