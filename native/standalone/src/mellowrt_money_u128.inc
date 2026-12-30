/* 128-bit unsigned arithmetic and map helpers for exact decimal money. */

#define MONEY_MAX_SCALE 8

typedef struct {
    uint64_t hi;
    uint64_t lo;
} MU128;

typedef struct {
    int neg;
    uint64_t mag;
    int scale;
} MDecimal;

static MU128 mu128_from_u64(uint64_t v) {
    MU128 r;
    r.hi = 0;
    r.lo = v;
    return r;
}

static MU128 mu128_mul64(uint64_t a, uint64_t b) {
    uint64_t a0 = a & 0xffffffffull, a1 = a >> 32;
    uint64_t b0 = b & 0xffffffffull, b1 = b >> 32;
    uint64_t p0 = a0 * b0;
    uint64_t p1 = a0 * b1;
    uint64_t p2 = a1 * b0;
    uint64_t p3 = a1 * b1;
    uint64_t mid = (p0 >> 32) + (p1 & 0xffffffffull) + (p2 & 0xffffffffull);
    MU128 r;
    r.lo = (p0 & 0xffffffffull) | (mid << 32);
    r.hi = p3 + (p1 >> 32) + (p2 >> 32) + (mid >> 32);
    return r;
}

static int mu128_mul_u64_checked(MU128 a, uint64_t b, MU128 *out) {
    MU128 lo = mu128_mul64(a.lo, b);
    MU128 hi = mu128_mul64(a.hi, b);
    if (hi.hi != 0 || lo.hi > UINT64_MAX - hi.lo) return 0;
    out->lo = lo.lo;
    out->hi = lo.hi + hi.lo;
    return 1;
}

static int mu128_div_u64(MU128 n, uint64_t d, MU128 *q, uint64_t *rem) {
    uint64_t qhi = 0, qlo = 0, r = 0;
    int bit;
    if (d == 0) return 0;
    if (n.hi == 0) {
        q->hi = 0;
        q->lo = n.lo / d;
        *rem = n.lo % d;
        return 1;
    }
    qhi = n.hi / d;
    r = n.hi % d;
    for (bit = 63; bit >= 0; --bit) {
        int carry = (r >> 63) != 0;
        r = (r << 1) | ((n.lo >> bit) & 1ull);
        if (carry || r >= d) {
            r -= d;
            qlo |= (1ull << bit);
        }
    }
    q->hi = qhi;
    q->lo = qlo;
    *rem = r;
    return 1;
}

static int mu128_add_u64_checked(MU128 a, uint64_t b, MU128 *out) {
    uint64_t lo = a.lo + b;
    uint64_t carry = lo < a.lo ? 1ull : 0ull;
    if (carry && a.hi == UINT64_MAX) return 0;
    out->lo = lo;
    out->hi = a.hi + carry;
    return 1;
}

static int mu128_cmp(MU128 a, MU128 b) {
    if (a.hi != b.hi) return a.hi < b.hi ? -1 : 1;
    if (a.lo != b.lo) return a.lo < b.lo ? -1 : 1;
    return 0;
}

static int mu128_to_i64(MU128 m, int neg, int64_t *out) {
    if (m.hi != 0) return 0;
    if (neg) {
        if (m.lo > (uint64_t)INT64_MAX + 1ull) return 0;
        if (m.lo == (uint64_t)INT64_MAX + 1ull) *out = INT64_MIN;
        else *out = -(int64_t)m.lo;
        return 1;
    }
    if (m.lo > (uint64_t)INT64_MAX) return 0;
    *out = (int64_t)m.lo;
    return 1;
}

static int mu128_scale_up(MU128 m, int digits, MU128 *out) {
    while (digits > 0) {
        if (!mu128_mul_u64_checked(m, 10ull, &m)) return 0;
        --digits;
    }
    *out = m;
    return 1;
}

static int mu128_scale_down_round(MU128 m, int digits, MU128 *out) {
    int i, round_up = 0;
    if (digits <= 0) { *out = m; return 1; }
    for (i = 0; i < digits; ++i) {
        uint64_t rem = 0;
        if (!mu128_div_u64(m, 10ull, &m, &rem)) return 0;
        if (i == digits - 1) round_up = (rem >= 5ull);
    }
    if (round_up && !mu128_add_u64_checked(m, 1ull, &m)) return 0;
    *out = m;
    return 1;
}

static uint64_t u64_abs_i64(int64_t v, int *neg) {
    if (v < 0) {
        *neg = 1;
        return (uint64_t)(-(v + 1)) + 1ull;
    }
    *neg = 0;
    return (uint64_t)v;
}

static MValue money_owned_string(const char *src, size_t len) {
    char *buf = (char *)calloc(len + 1, 1);
    MValue v = mval_none();
    if (!buf) return v;
    if (src && len) memcpy(buf, src, len);
    buf[len] = '\0';
    v.tag = MVAL_STR;
    v.flags = 1u;
    v.as.str.ptr = buf;
    v.as.str.len = len;
    return v;
}

static int str_eq(const MValue *value, const char *text) {
    size_t n = strlen(text);
    return value && value->tag == MVAL_STR && value->as.str.len == n &&
           value->as.str.ptr && memcmp(value->as.str.ptr, text, n) == 0;
}

static const MValue *map_get_str(const MValue *map, const char *key) {
    if (!map || map->tag != MVAL_MAP) return NULL;
    for (size_t i = 0; i < map->as.map.len; ++i)
        if (str_eq(&map->as.map.keys[i], key)) return &map->as.map.values[i];
    return NULL;
}

static int is_money_map(const MValue *value) {
    const MValue *type = map_get_str(value, "type");
    return type && str_eq(type, "money");
}

static int currency_from_value(const MValue *value, char out[16]) {
    size_t i, n;
    if (!value || value->tag == MVAL_NONE) { snprintf(out, 16, "USD"); return 1; }
    if (value->tag != MVAL_STR || !value->as.str.ptr) return 0;
    n = value->as.str.len;
    while (n && value->as.str.ptr[n - 1] == ' ') n--;
    if (n == 0 || n >= 16) return 0;
    for (i = 0; i < n; ++i) {
        char ch = value->as.str.ptr[i];
        if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_')) return 0;
        out[i] = ch;
    }
    out[n] = '\0';
    return 1;
}
