/* Save fragment 5: JSON reader. Numbers without a fraction or exponent stay
 * integers, everything else becomes a float, and object keys keep file order. */

typedef struct {
    const char *p;
    const char *end;
    int depth;
} SvJson;

static int sv_json_value(SvJson *j, MValue *out);

static void sv_json_ws(SvJson *j) {
    while (j->p < j->end && (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r')) j->p++;
}

static int sv_hex4(const char *p, uint32_t *out) {
    uint32_t v = 0;
    int i;
    for (i = 0; i < 4; ++i) {
        char c = p[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (uint32_t)(c - 'A' + 10);
        else return 0;
    }
    *out = v;
    return 1;
}

static size_t sv_utf8(uint32_t cp, char out[4]) {
    if (cp < 0x80u) { out[0] = (char)cp; return 1; }
    if (cp < 0x800u) {
        out[0] = (char)(0xc0u | (cp >> 6));
        out[1] = (char)(0x80u | (cp & 0x3fu));
        return 2;
    }
    if (cp < 0x10000u) {
        out[0] = (char)(0xe0u | (cp >> 12));
        out[1] = (char)(0x80u | ((cp >> 6) & 0x3fu));
        out[2] = (char)(0x80u | (cp & 0x3fu));
        return 3;
    }
    out[0] = (char)(0xf0u | (cp >> 18));
    out[1] = (char)(0x80u | ((cp >> 12) & 0x3fu));
    out[2] = (char)(0x80u | ((cp >> 6) & 0x3fu));
    out[3] = (char)(0x80u | (cp & 0x3fu));
    return 4;
}

static int sv_json_string_raw(SvJson *j, char **out, size_t *out_len) {
    SvBuf b;
    memset(&b, 0, sizeof b);
    if (j->p >= j->end || *j->p != '"') return 0;
    j->p++;
    while (j->p < j->end) {
        unsigned char c = (unsigned char)*j->p++;
        if (c == '"') {
            if (b.failed) { free(b.data); return 0; }
            *out = b.data ? b.data : (char *)calloc(1, 1);
            *out_len = b.len;
            return *out != NULL;
        }
        if (c != '\\') { sv_buf_char(&b, (char)c); continue; }
        if (j->p >= j->end) break;
        c = (unsigned char)*j->p++;
        switch (c) {
        case '"': sv_buf_char(&b, '"'); break;
        case '\\': sv_buf_char(&b, '\\'); break;
        case '/': sv_buf_char(&b, '/'); break;
        case 'b': sv_buf_char(&b, '\b'); break;
        case 'f': sv_buf_char(&b, '\f'); break;
        case 'n': sv_buf_char(&b, '\n'); break;
        case 'r': sv_buf_char(&b, '\r'); break;
        case 't': sv_buf_char(&b, '\t'); break;
        case 'u': {
            uint32_t cp;
            char enc[4];
            size_t n;
            if (j->end - j->p < 4 || !sv_hex4(j->p, &cp)) { free(b.data); return 0; }
            j->p += 4;
            if (cp >= 0xd800u && cp <= 0xdbffu) {
                uint32_t low;
                if (j->end - j->p < 6 || j->p[0] != '\\' || j->p[1] != 'u' ||
                    !sv_hex4(j->p + 2, &low) || low < 0xdc00u || low > 0xdfffu) {
                    free(b.data);
                    return 0;
                }
                j->p += 6;
                cp = 0x10000u + ((cp - 0xd800u) << 10) + (low - 0xdc00u);
            } else if (cp >= 0xdc00u && cp <= 0xdfffu) {
                free(b.data);
                return 0;
            }
            n = sv_utf8(cp, enc);
            sv_buf_put(&b, enc, n);
            break;
        }
        default: free(b.data); return 0;
        }
    }
    free(b.data);
    return 0;
}

static int sv_json_number(SvJson *j, MValue *out) {
    const char *start = j->p;
    int is_float = 0;
    char text[64];
    size_t n;
    if (j->p < j->end && (*j->p == '-' || *j->p == '+')) j->p++;
    while (j->p < j->end) {
        char c = *j->p;
        if ((c >= '0' && c <= '9')) { j->p++; continue; }
        if (c == '.' || c == 'e' || c == 'E' || c == '+' || c == '-') { is_float = 1; j->p++; continue; }
        break;
    }
    n = (size_t)(j->p - start);
    if (!n || n >= sizeof text) return 0;
    memcpy(text, start, n);
    text[n] = '\0';
    if (!is_float) {
        char *endp = NULL;
        long long v = strtoll(text, &endp, 10);
        if (endp && *endp == '\0' && errno != ERANGE) { *out = mval_i64((int64_t)v); return 1; }
    }
    {
        char *endp = NULL;
        double v = strtod(text, &endp);
        if (!endp || *endp != '\0') return 0;
        *out = mval_f64(v);
        return 1;
    }
}

static int sv_json_object(SvJson *j, MValue *out) {
    *out = mval_none();
    out->tag = MVAL_MAP;
    j->p++;
    sv_json_ws(j);
    if (j->p < j->end && *j->p == '}') { j->p++; return 1; }
    for (;;) {
        char *key = NULL;
        size_t key_len = 0;
        MValue value = mval_none();
        sv_json_ws(j);
        if (!sv_json_string_raw(j, &key, &key_len)) { mvalue_free(out); return 0; }
        sv_json_ws(j);
        if (j->p >= j->end || *j->p != ':') { free(key); mvalue_free(out); return 0; }
        j->p++;
        if (!sv_json_value(j, &value)) { free(key); mvalue_free(out); return 0; }
        if (!sv_map_set(out, key, key_len, value)) { free(key); mvalue_free(&value); mvalue_free(out); return 0; }
        free(key);
        sv_json_ws(j);
        if (j->p < j->end && *j->p == ',') { j->p++; continue; }
        if (j->p < j->end && *j->p == '}') { j->p++; return 1; }
        mvalue_free(out);
        return 0;
    }
}

static int sv_json_array(SvJson *j, MValue *out) {
    *out = mval_none();
    out->tag = MVAL_LIST;
    j->p++;
    sv_json_ws(j);
    if (j->p < j->end && *j->p == ']') { j->p++; return 1; }
    for (;;) {
        MValue value = mval_none();
        if (!sv_json_value(j, &value)) { mvalue_free(out); return 0; }
        if (!sv_list_push(out, value)) { mvalue_free(&value); mvalue_free(out); return 0; }
        sv_json_ws(j);
        if (j->p < j->end && *j->p == ',') { j->p++; continue; }
        if (j->p < j->end && *j->p == ']') { j->p++; return 1; }
        mvalue_free(out);
        return 0;
    }
}

static int sv_json_value(SvJson *j, MValue *out) {
    *out = mval_none();
    sv_json_ws(j);
    if (j->p >= j->end || j->depth > SV_JSON_MAX_DEPTH) return 0;
    j->depth++;
    switch (*j->p) {
    case '{': if (!sv_json_object(j, out)) { j->depth--; return 0; } break;
    case '[': if (!sv_json_array(j, out)) { j->depth--; return 0; } break;
    case '"': {
        char *text = NULL;
        size_t len = 0;
        if (!sv_json_string_raw(j, &text, &len)) { j->depth--; return 0; }
        *out = sv_str(text, len);
        free(text);
        if (out->tag != MVAL_STR) { j->depth--; return 0; }
        break;
    }
    default: {
        size_t left = (size_t)(j->end - j->p);
        if (left >= 4 && memcmp(j->p, "true", 4) == 0) { j->p += 4; *out = mval_bool(1); }
        else if (left >= 5 && memcmp(j->p, "false", 5) == 0) { j->p += 5; *out = mval_bool(0); }
        else if (left >= 4 && memcmp(j->p, "null", 4) == 0) { j->p += 4; *out = mval_none(); }
        else if (left >= 3 && memcmp(j->p, "NaN", 3) == 0) { j->p += 3; *out = mval_f64(NAN); }
        else if (left >= 8 && memcmp(j->p, "Infinity", 8) == 0) { j->p += 8; *out = mval_f64(INFINITY); }
        else if (left >= 9 && memcmp(j->p, "-Infinity", 9) == 0) { j->p += 9; *out = mval_f64(-INFINITY); }
        else if (!sv_json_number(j, out)) { j->depth--; return 0; }
        break;
    }
    }
    j->depth--;
    return 1;
}

static int sv_json_loads(const char *text, size_t len, MValue *out) {
    SvJson j;
    j.p = text;
    j.end = text + len;
    j.depth = 0;
    if (!sv_json_value(&j, out)) return 0;
    sv_json_ws(&j);
    if (j.p != j.end) { mvalue_free(out); return 0; }
    return 1;
}
