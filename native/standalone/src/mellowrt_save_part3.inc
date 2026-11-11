/* Save fragment 3: owned values and the canonical JSON writer. */

static MValue sv_str(const char *text, size_t len) {
    char *buf = (char *)calloc(len + 1, 1);
    MValue v = mval_none();
    if (!buf) return v;
    if (len) memcpy(buf, text, len);
    v.tag = MVAL_STR;
    v.flags = 1u;
    v.as.str.ptr = buf;
    v.as.str.len = len;
    return v;
}

static MValue sv_clone(const MValue *src) {
    MValue out = mval_none();
    size_t i;
    if (!src) return out;
    switch (src->tag) {
    case MVAL_STR:
    case MVAL_BYTES:
        out = sv_str(src->as.str.ptr ? src->as.str.ptr : "", src->as.str.len);
        out.tag = src->tag;
        break;
    case MVAL_LIST:
        out.tag = MVAL_LIST;
        out.as.list.cap = src->as.list.len;
        out.as.list.items = src->as.list.len ? (MValue *)calloc(src->as.list.len, sizeof(MValue)) : NULL;
        if (src->as.list.len && !out.as.list.items) return mval_none();
        for (i = 0; i < src->as.list.len; ++i) {
            out.as.list.items[i] = sv_clone(&src->as.list.items[i]);
            out.as.list.len++;
        }
        break;
    case MVAL_MAP:
        out.tag = MVAL_MAP;
        out.as.map.cap = src->as.map.len;
        out.as.map.keys = src->as.map.len ? (MValue *)calloc(src->as.map.len, sizeof(MValue)) : NULL;
        out.as.map.values = src->as.map.len ? (MValue *)calloc(src->as.map.len, sizeof(MValue)) : NULL;
        if (src->as.map.len && (!out.as.map.keys || !out.as.map.values)) { mvalue_free(&out); return mval_none(); }
        for (i = 0; i < src->as.map.len; ++i) {
            out.as.map.keys[i] = sv_clone(&src->as.map.keys[i]);
            out.as.map.values[i] = sv_clone(&src->as.map.values[i]);
            out.as.map.len++;
        }
        break;
    default:
        out = *src;
        break;
    }
    return out;
}

static int sv_map_new(MValue *out) {
    *out = mval_none();
    out->tag = MVAL_MAP;
    return 1;
}

static MValue *sv_map_find(MValue *map, const char *key, size_t len) {
    size_t i;
    for (i = 0; i < map->as.map.len; ++i) {
        const MValue *k = &map->as.map.keys[i];
        if (k->tag == MVAL_STR && k->as.str.len == len && k->as.str.ptr &&
            memcmp(k->as.str.ptr, key, len) == 0)
            return &map->as.map.values[i];
    }
    return NULL;
}

/* Insertion order is preserved and a repeated key keeps its original slot,
 * which is what the reference dict does. */
static int sv_map_set(MValue *map, const char *key, size_t len, MValue value) {
    MValue *slot = sv_map_find(map, key, len);
    if (slot) {
        mvalue_free(slot);
        *slot = value;
        return 1;
    }
    if (map->as.map.len >= map->as.map.cap) {
        size_t cap = map->as.map.cap ? map->as.map.cap * 2 : 8;
        MValue *keys = (MValue *)realloc(map->as.map.keys, cap * sizeof(MValue));
        MValue *values;
        if (!keys) return 0;
        map->as.map.keys = keys;
        values = (MValue *)realloc(map->as.map.values, cap * sizeof(MValue));
        if (!values) return 0;
        map->as.map.values = values;
        map->as.map.cap = cap;
    }
    map->as.map.keys[map->as.map.len] = sv_str(key, len);
    map->as.map.values[map->as.map.len] = value;
    map->as.map.len++;
    return 1;
}

static int sv_list_push(MValue *list, MValue item) {
    if (list->as.list.len >= list->as.list.cap) {
        size_t cap = list->as.list.cap ? list->as.list.cap * 2 : 8;
        MValue *items = (MValue *)realloc(list->as.list.items, cap * sizeof(MValue));
        if (!items) return 0;
        list->as.list.items = items;
        list->as.list.cap = cap;
    }
    list->as.list.items[list->as.list.len++] = item;
    return 1;
}

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int failed;
} SvBuf;

static void sv_buf_put(SvBuf *b, const char *text, size_t n) {
    if (b->failed) return;
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap ? b->cap : 128;
        char *data;
        while (cap < b->len + n + 1) cap *= 2;
        data = (char *)realloc(b->data, cap);
        if (!data) { b->failed = 1; return; }
        b->data = data;
        b->cap = cap;
    }
    if (n) memcpy(b->data + b->len, text, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void sv_buf_char(SvBuf *b, char c) { sv_buf_put(b, &c, 1); }

/* Shortest round-trip digits, then the reference's fixed/scientific switch:
 * exponent below -4 or at least 16 goes scientific, everything else stays
 * fixed with a trailing ".0" so a float never looks like an int. */
static void sv_fmt_double(double v, char *out, size_t cap) {
    char digits[64], mant[64];
    int prec, exp = 0, ndigits = 0, i;
    double parsed;
    if (isnan(v)) { snprintf(out, cap, "NaN"); return; }
    if (isinf(v)) { snprintf(out, cap, v < 0 ? "-Infinity" : "Infinity"); return; }
    if (v == 0.0) { snprintf(out, cap, signbit(v) ? "-0.0" : "0.0"); return; }
    for (prec = 1; prec <= 17; ++prec) {
        snprintf(digits, sizeof digits, "%.*e", prec - 1, v);
        parsed = strtod(digits, NULL);
        if (parsed == v) break;
    }
    {
        const char *e = strchr(digits, 'e');
        const char *p = digits;
        if (*p == '-') { out[0] = '-'; }
        if (*p == '-' || *p == '+') p++;
        while (*p && *p != 'e') {
            if (*p != '.') mant[ndigits++] = *p;
            p++;
        }
        mant[ndigits] = '\0';
        exp = e ? atoi(e + 1) : 0;
    }
    while (ndigits > 1 && mant[ndigits - 1] == '0') mant[--ndigits] = '\0';
    {
        char body[128];
        size_t n = 0;
        int sign = (v < 0 || signbit(v)) ? 1 : 0;
        if (exp >= -4 && exp < 16) {
            if (exp >= 0) {
                int int_digits = exp + 1;
                for (i = 0; i < int_digits; ++i) body[n++] = i < ndigits ? mant[i] : '0';
                body[n++] = '.';
                if (ndigits > int_digits) {
                    for (i = int_digits; i < ndigits; ++i) body[n++] = mant[i];
                } else {
                    body[n++] = '0';
                }
            } else {
                body[n++] = '0';
                body[n++] = '.';
                for (i = 0; i < -exp - 1; ++i) body[n++] = '0';
                for (i = 0; i < ndigits; ++i) body[n++] = mant[i];
            }
        } else {
            body[n++] = mant[0];
            if (ndigits > 1) {
                body[n++] = '.';
                for (i = 1; i < ndigits; ++i) body[n++] = mant[i];
            }
            n += (size_t)snprintf(body + n, sizeof body - n, "e%c%02d", exp < 0 ? '-' : '+', exp < 0 ? -exp : exp);
        }
        body[n] = '\0';
        snprintf(out, cap, "%s%s", sign ? "-" : "", body);
    }
}

static void sv_json_string(SvBuf *b, const char *text, size_t len) {
    static const char hex[] = "0123456789abcdef";
    size_t i;
    sv_buf_char(b, '"');
    for (i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)text[i];
        switch (c) {
        case '"': sv_buf_put(b, "\\\"", 2); break;
        case '\\': sv_buf_put(b, "\\\\", 2); break;
        case '\n': sv_buf_put(b, "\\n", 2); break;
        case '\r': sv_buf_put(b, "\\r", 2); break;
        case '\t': sv_buf_put(b, "\\t", 2); break;
        case '\b': sv_buf_put(b, "\\b", 2); break;
        case '\f': sv_buf_put(b, "\\f", 2); break;
        default:
            if (c < 0x20) {
                char esc[6] = { '\\', 'u', '0', '0', hex[c >> 4], hex[c & 15] };
                sv_buf_put(b, esc, 6);
            } else {
                sv_buf_char(b, (char)c);
            }
        }
    }
    sv_buf_char(b, '"');
}
