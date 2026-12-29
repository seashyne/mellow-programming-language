/* Canonical syntax validator for `mellow check --strict`.
 * Enforces the permanent Mellow Canonical Syntax (v3.5.0 — Clean `end` Edition):
 *   let / const / function (or fn) / struct / enum / if / elif / else / match /
 *   case / for .. in 0..n / while / try / catch / finally / raise / end /
 *   none / != / '#' comments / print() / list.push().
 * No trailing ':' on block headers, no 'then', no 'do', no '{}' or ';'.
 * Legacy compatibility aliases remain runnable via `mellow run`. */

static int canon_is_ident_char(unsigned char ch) {
    return isalnum(ch) || ch == '_';
}

static int canon_word_starts(const char *s, const char *kw) {
    size_t n = strlen(kw);
    return strncmp(s, kw, n) == 0 && (s[n] == '\0' || isspace((unsigned char)s[n]));
}

static int canon_word_ends(const char *s, const char *kw) {
    size_t slen = strlen(s), n = strlen(kw);
    if (slen < n || strcmp(s + slen - n, kw) != 0) return 0;
    return slen == n || isspace((unsigned char)s[slen - n - 1]);
}

static int canon_has_word(const char *s, const char *kw, int reject_after_dot) {
    size_t n = strlen(kw);
    for (const char *p = s; *p; ++p) {
        if (strncmp(p, kw, n) == 0) {
            int ok_l = (p == s) || (!canon_is_ident_char((unsigned char)p[-1]) &&
                                    (!reject_after_dot || p[-1] != '.'));
            int ok_r = !p[n] || !canon_is_ident_char((unsigned char)p[n]);
            if (ok_l && ok_r) return 1;
        }
    }
    return 0;
}

static void canon_strip_strings_and_comment(const char *src, char *out, size_t cap,
                                            int *saw_dash_comment, int *saw_slash_comment) {
    char quote = 0;
    size_t w = 0;
    *saw_dash_comment = 0;
    *saw_slash_comment = 0;
    for (size_t i = 0; src[i] && w + 1 < cap; ++i) {
        char ch = src[i];
        if (quote) {
            if (ch == '\\' && src[i + 1]) { i++; out[w++] = ' '; continue; }
            if (ch == quote) quote = 0;
            out[w++] = ' ';
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; out[w++] = ' '; continue; }
        if (ch == '#') break;
        if (ch == '-' && src[i + 1] == '-') { *saw_dash_comment = 1; break; }
        if (ch == '/' && src[i + 1] == '/') { *saw_slash_comment = 1; break; }
        out[w++] = ch;
    }
    while (w > 0 && isspace((unsigned char)out[w - 1])) w--;
    out[w] = '\0';
}

typedef struct MDiagList MDiagList;
static MDiagList *g_canon_collector = NULL;
static int g_canon_cur_col = 1;

static void canon_report_diag(const char *path, int line, const char *msg, int *issues);

static void canon_report(const char *path, int line, const char *msg, int *issues) {
    canon_report_diag(path, line, msg, issues);
}

static int canon_is_block_header(const char *t) {
    return canon_word_starts(t, "function") || canon_word_starts(t, "fn") ||
           canon_word_starts(t, "export") ||
           canon_word_starts(t, "struct") || canon_word_starts(t, "enum") ||
           canon_word_starts(t, "if") || canon_word_starts(t, "elif") ||
           strcmp(t, "else:") == 0 || canon_word_starts(t, "for") ||
           canon_word_starts(t, "while") || canon_word_starts(t, "match") ||
           canon_word_starts(t, "case") || strcmp(t, "try:") == 0 ||
           canon_word_starts(t, "catch") || strcmp(t, "finally:") == 0;
}

static void canon_check_line(const char *path, int line_num, const char *raw, int *issues) {
    char clean[1024];
    int dash_c = 0, slash_c = 0;
    canon_strip_strings_and_comment(raw, clean, sizeof(clean), &dash_c, &slash_c);
    if (dash_c) canon_report(path, line_num, "use '#' for comments instead of '--'", issues);
    if (slash_c) canon_report(path, line_num, "use '#' for comments instead of '//'", issues);
    const char *t = clean;
    while (*t && isspace((unsigned char)*t)) t++;
    if (!*t) return;
    size_t tlen = strlen(t);

    if (strstr(t, "~=")) canon_report(path, line_num, "use '!=' instead of '~='", issues);
    if (canon_has_word(t, "nil", 1)) canon_report(path, line_num, "use 'none' instead of 'nil'", issues);
    if (canon_has_word(t, "null", 1)) canon_report(path, line_num, "use 'none' instead of 'null'", issues);
    if (canon_has_word(t, "lambda", 1)) canon_report(path, line_num, "use 'fn(x): ...' instead of 'lambda'", issues);

    if (canon_word_starts(t, "local")) canon_report(path, line_num, "use 'let' instead of 'local'", issues);
    else if (canon_word_starts(t, "var")) canon_report(path, line_num, "use 'let' instead of 'var'", issues);
    else if (canon_word_starts(t, "keep")) canon_report(path, line_num, "use 'let' (or 'const') instead of 'keep'", issues);
    else if (canon_word_starts(t, "def")) canon_report(path, line_num, "use 'function' (or 'fn') instead of 'def'", issues);
    else if (starts(t, "export def ")) canon_report(path, line_num, "use 'export function' (or 'export fn') instead of 'export def'", issues);
    else if (canon_word_starts(t, "skill")) canon_report(path, line_num, "use 'function' (or 'fn') instead of 'skill'", issues);
    else if (canon_word_starts(t, "check")) canon_report(path, line_num, "use 'if' instead of 'check'", issues);
    else if (canon_word_starts(t, "also")) canon_report(path, line_num, "use 'elif' instead of 'also'", issues);
    else if (canon_word_starts(t, "elseif")) canon_report(path, line_num, "use 'elif' instead of 'elseif'", issues);
    else if (canon_word_starts(t, "show")) canon_report(path, line_num, "use 'print(...)' instead of 'show'", issues);
    else if (canon_word_starts(t, "throw")) canon_report(path, line_num, "use 'raise' instead of 'throw'", issues);
    else if (canon_word_starts(t, "put") && canon_has_word(t, "into", 1))
        canon_report(path, line_num, "use 'list.push(xs, val)' instead of 'put ... into'", issues);
    else if (strcmp(t, "repeat:") == 0 || strcmp(t, "repeat") == 0)
        canon_report(path, line_num, "use 'while ... end' instead of 'repeat'", issues);
    else if (canon_word_starts(t, "until"))
        canon_report(path, line_num, "use 'while ... end' instead of 'until'", issues);
    else if (canon_word_starts(t, "loop"))
        canon_report(path, line_num, "use 'for i in 0..n ... end' instead of 'loop'", issues);

    if (tlen > 1 && t[tlen - 1] == ':' && canon_is_block_header(t)) {
        canon_report(path, line_num, "omit ':' on block headers and close blocks with 'end'", issues);
    }
    if ((canon_word_starts(t, "if") || canon_word_starts(t, "elif") || canon_word_starts(t, "elseif")) &&
        (canon_word_ends(t, "then") || canon_has_word(t, "then", 1))) {
        canon_report(path, line_num, "omit 'then' in canonical v3.5.0 (use 'if cond ... end')", issues);
    } else if ((canon_word_starts(t, "for") || canon_word_starts(t, "while")) &&
               (canon_word_ends(t, "do") || canon_has_word(t, "do", 1))) {
        canon_report(path, line_num, "omit 'do' in canonical v3.5.0 (use 'for/while ... end')", issues);
    }

    if (canon_word_starts(t, "for") && !canon_has_word(t, "in", 1)) {
        const char *rest = t + 3;
        while (*rest && isspace((unsigned char)*rest)) rest++;
        if (find_assignment(rest) > 0)
            canon_report(path, line_num, "use 'for i in start..=stop ... end' instead of Lua numeric 'for'", issues);
    }
}

int mellow_check_canonical_file(const char *path) {
    char *source = read_text_file(path);
    if (!source) {
        fprintf(stderr, "cannot open %s\n", path ? path : "<null>");
        return -1;
    }
    int *ai_map = NULL, *ai_cmap = NULL;
    size_t ai_map_len = 0;
    if (mellow_is_ai_source(source, path)) {
        char *decoded = NULL;
        size_t dlen = 0;
        int ok = mellow_decode_ai_source_mapped_ex(source, &decoded, &dlen, &ai_map, &ai_cmap, &ai_map_len);
        free(source);
        if (!ok || !decoded) { free(ai_map); free(ai_cmap); return -1; }
        source = decoded;
    }
    int issues = 0, line_num = 1;
    const char *p = source, *start = source;
    for (;;) {
        if (*p == '\n' || *p == '\0') {
            size_t len = (size_t)(p - start);
            if (len > 0 && start[len - 1] == '\r') len--;
            char line[1024];
            if (len >= sizeof(line)) len = sizeof(line) - 1;
            memcpy(line, start, len);
            line[len] = '\0';
            int has_m = (ai_map && line_num >= 1 && (size_t)line_num <= ai_map_len);
            int rep_line = has_m ? ai_map[line_num - 1] : line_num;
            g_canon_cur_col = (has_m && ai_cmap) ? ai_cmap[line_num - 1] : 1;
            canon_check_line(path, rep_line, line, &issues);
            g_canon_cur_col = 1;
            if (*p == '\0') break;
            start = ++p;
            line_num++;
            continue;
        }
        p++;
    }
    free(ai_map);
    free(ai_cmap);
    free(source);
    return issues;
}
