/* Exact decimal string/value parsing and formatting for mellowrt_money.c. */

static int parse_decimal_string(const char *s, size_t n, int max_scale, MDecimal *out) {
    int neg = 0, scale = 0, seen_digit = 0, round_up = 0, extra = 0;
    size_t i = 0;
    uint64_t mag = 0;
    if (!s || !out) return 0;
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    if (i < n && (s[i] == '-' || s[i] == '+')) {
        if (s[i] == '-') neg = 1;
        i++;
    }
    while (i < n && s[i] >= '0' && s[i] <= '9') {
        uint64_t digit = (uint64_t)(s[i] - '0');
        seen_digit = 1;
        if (mag > (UINT64_MAX - digit) / 10ull) return 0;
        mag = mag * 10ull + digit;
        i++;
    }
    if (i < n && s[i] == '.') {
        i++;
        while (i < n && s[i] >= '0' && s[i] <= '9') {
            uint64_t digit = (uint64_t)(s[i] - '0');
            seen_digit = 1;
            if (max_scale >= 0 && scale >= max_scale) {
                if (extra == 0 && digit >= 5ull) round_up = 1;
                extra = 1;
            } else {
                if (mag > (UINT64_MAX - digit) / 10ull) return 0;
                mag = mag * 10ull + digit;
                scale++;
            }
            i++;
        }
    }
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    if (!seen_digit || i != n) return 0;
    if (round_up) {
        if (mag == UINT64_MAX) return 0;
        mag += 1ull;
    }
    if (max_scale >= 0) {
        while (scale < max_scale) {
            if (mag > UINT64_MAX / 10ull) return 0;
            mag *= 10ull;
            scale++;
        }
    }
    if (mag == 0) neg = 0;
    if (neg) {
        if (mag > (uint64_t)INT64_MAX + 1ull) return 0;
    } else if (mag > (uint64_t)INT64_MAX) {
        return 0;
    }
    out->neg = neg;
    out->mag = mag;
    out->scale = scale;
    return 1;
}

static int parse_decimal_value(const MValue *value, int max_scale, MDecimal *out) {
    if (!value || !out) return 0;
    if (is_money_map(value)) {
        const MValue *amount = map_get_str(value, "amount");
        return parse_decimal_value(amount, max_scale, out);
    }
    if (value->tag == MVAL_STR) {
        if (!value->as.str.ptr) return 0;
        return parse_decimal_string(value->as.str.ptr, value->as.str.len, max_scale, out);
    }
    if (value->tag == MVAL_I64) {
        int neg = 0, scale = 0;
        uint64_t mag = u64_abs_i64(value->as.i64, &neg);
        if (max_scale >= 0) {
            while (scale < max_scale) {
                if (mag > UINT64_MAX / 10ull) return 0;
                mag *= 10ull;
                scale++;
            }
        }
        if (mag == 0) neg = 0;
        if (!neg && mag > (uint64_t)INT64_MAX) return 0;
        if (neg && mag > (uint64_t)INT64_MAX + 1ull) return 0;
        out->neg = neg;
        out->mag = mag;
        out->scale = scale;
        return 1;
    }
    if (value->tag == MVAL_F64 && isfinite(value->as.f64)) {
        char buf[64];
        snprintf(buf, sizeof(buf), "%.15g", value->as.f64);
        if (strchr(buf, 'e') || strchr(buf, 'E')) {
            snprintf(buf, sizeof(buf), "%.8f", value->as.f64);
            size_t len = strlen(buf);
            while (len > 0 && buf[len - 1] == '0') buf[--len] = '\0';
            if (len > 0 && buf[len - 1] == '.') buf[--len] = '\0';
        }
        return parse_decimal_string(buf, strlen(buf), max_scale, out);
    }
    return 0;
}

static void format_decimal(MDecimal d, char out[64]) {
    uint64_t div = 1ull, whole, frac;
    if (d.mag == 0) d.neg = 0;
    for (int i = 0; i < d.scale; ++i) div *= 10ull;
    whole = d.mag / div;
    frac = d.mag % div;
    if (d.scale == 0) {
        snprintf(out, 64, "%s%llu", d.neg ? "-" : "", (unsigned long long)whole);
    } else {
        snprintf(out, 64, "%s%llu.%0*llu", d.neg ? "-" : "",
                 (unsigned long long)whole, d.scale, (unsigned long long)frac);
    }
}

static MValue money_make_decimal(MDecimal d, const char *currency) {
    MValue v = mval_none();
    char amount[64];
    v.tag = MVAL_MAP;
    v.as.map.len = v.as.map.cap = 3;
    v.as.map.keys = (MValue *)calloc(3, sizeof(MValue));
    v.as.map.values = (MValue *)calloc(3, sizeof(MValue));
    if (!v.as.map.keys || !v.as.map.values) {
        free(v.as.map.keys);
        free(v.as.map.values);
        return mval_none();
    }
    format_decimal(d, amount);
    v.as.map.keys[0] = money_owned_string("type", 4);
    v.as.map.values[0] = money_owned_string("money", 5);
    v.as.map.keys[1] = money_owned_string("currency", 8);
    v.as.map.values[1] = money_owned_string(currency ? currency : "USD", strlen(currency ? currency : "USD"));
    v.as.map.keys[2] = money_owned_string("amount", 6);
    v.as.map.values[2] = money_owned_string(amount, strlen(amount));
    return v;
}

int mellowrt_money_cents(const MValue *value, int64_t *out) {
    MDecimal d;
    if (!value || !out || !parse_decimal_value(value, 2, &d)) return 0;
    return mu128_to_i64(mu128_from_u64(d.mag), d.neg, out);
}

void mellowrt_money_format_cents(int64_t cents, char out[64]) {
    MDecimal d;
    d.mag = u64_abs_i64(cents, &d.neg);
    d.scale = 2;
    format_decimal(d, out);
}

MValue mellowrt_money_make(int64_t cents, const char *currency) {
    MDecimal d;
    d.mag = u64_abs_i64(cents, &d.neg);
    d.scale = 2;
    return money_make_decimal(d, currency);
}
