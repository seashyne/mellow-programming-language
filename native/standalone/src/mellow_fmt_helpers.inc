/* Helper routines for `mellow fmt`: dynamic buffer, comment splitting,
 * bracket-depth counting, and token/prefix canonicalization. */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} FmtBuf;

static int fb_reserve(FmtBuf *b, size_t extra) {
    if (b->len + extra + 1 <= b->cap) return 1;
    size_t next = b->cap ? b->cap * 2 : 1024;
    while (next < b->len + extra + 1) next *= 2;
    char *p = (char *)realloc(b->data, next);
    if (!p) return 0;
    b->data = p;
    b->cap = next;
    return 1;
}

static int fb_putn(FmtBuf *b, const char *s, size_t n) {
    if (!fb_reserve(b, n)) return 0;
    if (n) memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    return 1;
}

static int fb_putc(FmtBuf *b, char ch) {
    return fb_putn(b, &ch, 1);
}

static int fb_puts(FmtBuf *b, const char *s) {
    return s ? fb_putn(b, s, strlen(s)) : 1;
}

static int fb_put_indent(FmtBuf *b, int depth) {
    int spaces = depth * 4;
    if (!fb_reserve(b, (size_t)spaces)) return 0;
    if (spaces > 0) memset(b->data + b->len, ' ', (size_t)spaces);
    b->len += (size_t)spaces;
    b->data[b->len] = '\0';
    return 1;
}

static int fmt_is_ident(unsigned char ch) {
    return isalnum(ch) || ch == '_';
}

static int fmt_word_starts(const char *s, const char *kw) {
    size_t n = strlen(kw);
    return strncmp(s, kw, n) == 0 && (s[n] == '\0' || isspace((unsigned char)s[n]));
}

static int fmt_word_ends(const char *s, const char *kw) {
    size_t slen = strlen(s), n = strlen(kw);
    if (slen < n || strcmp(s + slen - n, kw) != 0) return 0;
    return slen == n || isspace((unsigned char)s[slen - n - 1]);
}

/* Split raw line into trimmed code + optional comment (rewriting `--`/`//` to `#`). */
static void fmt_split_line(const char *raw, size_t len, char *code, size_t code_cap,
                           char *comment, size_t cmt_cap, int *raw_indent, int *cmt_gap) {
    size_t i = 0;
    int ind = 0;
    while (i < len && (raw[i] == ' ' || raw[i] == '\t')) {
        ind += (raw[i] == '\t') ? 4 : 1;
        i++;
    }
    *raw_indent = ind;
    *cmt_gap = 1;
    comment[0] = '\0';

    char quote = 0;
    int depth = 0;
    size_t code_end = len, cmt_start = len;
    int cmt_skip = 0;
    for (size_t k = i; k < len; ++k) {
        char ch = raw[k];
        if (quote) {
            if (ch == '\\' && k + 1 < len) { k++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '(' || ch == '[' || ch == '{') { depth++; continue; }
        if ((ch == ')' || ch == ']' || ch == '}') && depth > 0) { depth--; continue; }
        if (depth == 0 && ch == '#') { cmt_start = k; cmt_skip = 1; code_end = k; break; }
        if (depth == 0 && ch == '-' && k + 1 < len && raw[k + 1] == '-') {
            cmt_start = k; cmt_skip = 2; code_end = k; break;
        }
        if (depth == 0 && ch == '/' && k + 1 < len && raw[k + 1] == '/') {
            cmt_start = k; cmt_skip = 2; code_end = k; break;
        }
    }
    size_t ce = code_end;
    while (ce > i && isspace((unsigned char)raw[ce - 1])) ce--;
    if (cmt_start < len && ce > i) {
        int gap = (int)(cmt_start - ce);
        *cmt_gap = gap > 2 ? 2 : (gap < 1 ? 1 : gap);
    }
    size_t clen = ce > i ? ce - i : 0;
    if (clen >= code_cap) clen = code_cap - 1;
    if (clen) memcpy(code, raw + i, clen);
    code[clen] = '\0';

    if (cmt_start < len) {
        size_t rest_s = cmt_start + (size_t)cmt_skip;
        size_t rest_e = len;
        while (rest_e > rest_s && isspace((unsigned char)raw[rest_e - 1])) rest_e--;
        size_t w = 0;
        if (cmt_cap > 2) {
            comment[w++] = '#';
            if (cmt_skip == 2 && rest_s < rest_e && raw[rest_s] != ' ' && raw[rest_s] != '\t')
                comment[w++] = ' ';
            size_t copy_n = rest_e - rest_s;
            if (copy_n >= cmt_cap - w) copy_n = cmt_cap - w - 1;
            if (copy_n) memcpy(comment + w, raw + rest_s, copy_n);
            w += copy_n;
        }
        comment[w] = '\0';
    }
}

/* Count bracket delta outside string literals and leading closing brackets. */
static int fmt_leading_closes(const char *s) {
    int n = 0;
    while (s[n] == ']' || s[n] == '}' || s[n] == ')') n++;
    return n;
}

static int fmt_bracket_delta(const char *s) {
    char quote = 0;
    int d = 0;
    for (size_t i = 0; s[i]; ++i) {
        char ch = s[i];
        if (quote) {
            if (ch == '\\' && s[i + 1]) { i++; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '(' || ch == '[' || ch == '{') d++;
        else if (ch == ')' || ch == ']' || ch == '}') d--;
    }
    return d;
}

/* Rewrite `~=`, `nil`, `null` outside string literals into canonical forms. */
static void fmt_rewrite_expr_tokens(const char *in, char *out, size_t cap) {
    char quote = 0;
    size_t w = 0;
    for (size_t i = 0; in[i] && w + 8 < cap; ) {
        char ch = in[i];
        if (quote) {
            out[w++] = ch;
            if (ch == '\\' && in[i + 1]) { out[w++] = in[i + 1]; i += 2; continue; }
            if (ch == quote) quote = 0;
            i++;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; out[w++] = ch; i++; continue; }
        if (ch == '~' && in[i + 1] == '=') { out[w++] = '!'; out[w++] = '='; i += 2; continue; }
        int ok_l = (i == 0) || (!fmt_is_ident((unsigned char)in[i - 1]) && in[i - 1] != '.');
        if (ok_l && strncmp(in + i, "nil", 3) == 0 && !fmt_is_ident((unsigned char)in[i + 3])) {
            memcpy(out + w, "none", 4); w += 4; i += 3; continue;
        }
        if (ok_l && strncmp(in + i, "null", 4) == 0 && !fmt_is_ident((unsigned char)in[i + 4])) {
            memcpy(out + w, "none", 4); w += 4; i += 4; continue;
        }
        out[w++] = ch;
        i++;
    }
    out[w] = '\0';
}

static void fmt_rewrite_stmt_prefix(char *buf, size_t cap) {
    static const struct { const char *from; const char *to; } map[] = {
        {"export def ", "export function "}, {"local ", "let "}, {"var ", "let "},
        {"keep ", "let "}, {"def ", "function "},
        {"skill ", "function "}, {"check ", "if "}, {"also ", "elif "},
        {"elseif ", "elif "}, {"throw ", "raise "}
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); ++i) {
        size_t fl = strlen(map[i].from), tl = strlen(map[i].to);
        if (strncmp(buf, map[i].from, fl) == 0) {
            size_t rem = strlen(buf + fl);
            if (tl + rem + 1 <= cap) {
                memmove(buf + tl, buf + fl, rem + 1);
                memcpy(buf, map[i].to, tl);
            }
            return;
        }
    }
    if (starts(buf, "show ")) {
        char tmp[1024];
        const char *arg = trim(buf + 5);
        snprintf(tmp, sizeof(tmp), "print(%s)", arg);
        snprintf(buf, cap, "%s", tmp);
    }
}

/* True when ':' separates a lambda parameter list from its body expression. */
static int ai_is_lambda_colon(const char *in, size_t colon_pos) {
    size_t k = colon_pos;
    while (k > 0 && (in[k - 1] == ' ' || in[k - 1] == '\t')) k--;
    if (k > 0 && in[k - 1] == ')') {
        int depth = 0;
        size_t j = k;
        while (j > 0) {
            j--;
            if (in[j] == ')') depth++;
            else if (in[j] == '(') { depth--; if (depth == 0) break; }
        }
        if (depth == 0) {
            while (j > 0 && (in[j - 1] == ' ' || in[j - 1] == '\t')) j--;
            size_t we = j;
            while (j > 0 && (isalnum((unsigned char)in[j - 1]) || in[j - 1] == '_')) j--;
            size_t wl = we - j;
            if ((wl == 2 && memcmp(in + j, "fn", 2) == 0) ||
                (wl == 5 && memcmp(in + j, "skill", 5) == 0) ||
                (wl == 8 && memcmp(in + j, "function", 8) == 0)) return 1;
        }
    }
    size_t j = k;
    while (j > 0 && (isalnum((unsigned char)in[j - 1]) || in[j - 1] == '_' ||
                     in[j - 1] == ',' || in[j - 1] == ' ' || in[j - 1] == '\t')) j--;
    while (j < k && (in[j] == ' ' || in[j] == '\t')) j++;
    return (k - j >= 7) && memcmp(in + j, "lambda", 6) == 0 && (in[j + 6] == ' ' || in[j + 6] == '\t');
}
