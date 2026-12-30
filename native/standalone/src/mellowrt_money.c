#include "mellowrt_money.h"

#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mellowrt_money_u128.inc"
#include "mellowrt_money_dec.inc"

static int money_parts_decimal(const MValue *value, MDecimal *out, char currency[16]) {
    if (is_money_map(value)) {
        const MValue *cur = map_get_str(value, "currency");
        if (!currency_from_value(cur, currency)) return 0;
        if (!parse_decimal_value(value, -1, out)) return 0;
        return out->scale <= MONEY_MAX_SCALE;
    }
    snprintf(currency, 16, "USD");
    if (!parse_decimal_value(value, 2, out)) return 0;
    return 1;
}

static int same_currency(const char *a, const char *b) {
    return strcmp(a ? a : "USD", b ? b : "USD") == 0;
}

static int decimal_align(MDecimal a, MDecimal b, MU128 *ma, MU128 *mb, int *scale) {
    int target = a.scale > b.scale ? a.scale : b.scale;
    if (!mu128_scale_up(mu128_from_u64(a.mag), target - a.scale, ma)) return 0;
    if (!mu128_scale_up(mu128_from_u64(b.mag), target - b.scale, mb)) return 0;
    *scale = target;
    return 1;
}

static int decimal_add_sub(MDecimal a, MDecimal b, int is_sub, MDecimal *out) {
    MU128 ma, mb, res;
    int scale = 0, neg = 0;
    int64_t signed_val = 0;
    if (is_sub && b.mag != 0) b.neg = !b.neg;
    if (!decimal_align(a, b, &ma, &mb, &scale)) return 0;
    if (a.neg == b.neg) {
        uint64_t carry = 0;
        res.lo = ma.lo + mb.lo;
        carry = res.lo < ma.lo ? 1ull : 0ull;
        if (ma.hi > UINT64_MAX - mb.hi || ma.hi + mb.hi > UINT64_MAX - carry) return 0;
        res.hi = ma.hi + mb.hi + carry;
        neg = a.neg;
    } else {
        int cmp = mu128_cmp(ma, mb);
        if (cmp == 0) {
            res = mu128_from_u64(0);
            neg = 0;
        } else if (cmp > 0) {
            uint64_t borrow = ma.lo < mb.lo ? 1ull : 0ull;
            res.lo = ma.lo - mb.lo;
            res.hi = ma.hi - mb.hi - borrow;
            neg = a.neg;
        } else {
            uint64_t borrow = mb.lo < ma.lo ? 1ull : 0ull;
            res.lo = mb.lo - ma.lo;
            res.hi = mb.hi - ma.hi - borrow;
            neg = b.neg;
        }
    }
    if (!mu128_to_i64(res, neg, &signed_val)) return 0;
    out->mag = u64_abs_i64(signed_val, &out->neg);
    out->scale = scale;
    return 1;
}

static int decimal_cmp(MDecimal a, MDecimal b, int *cmp) {
    MU128 ma, mb;
    int scale = 0, mag_cmp;
    if (a.mag == 0) a.neg = 0;
    if (b.mag == 0) b.neg = 0;
    if (a.neg != b.neg) {
        *cmp = a.neg ? -1 : 1;
        return 1;
    }
    if (!decimal_align(a, b, &ma, &mb, &scale)) return 0;
    mag_cmp = mu128_cmp(ma, mb);
    *cmp = a.neg ? -mag_cmp : mag_cmp;
    return 1;
}

static int decimal_mul(MDecimal a, MDecimal factor, MDecimal *out) {
    MU128 prod = mu128_mul64(a.mag, factor.mag);
    MU128 rounded;
    int64_t signed_val = 0;
    int neg = (a.neg != factor.neg);
    if (!mu128_scale_down_round(prod, factor.scale, &rounded)) return 0;
    if (!mu128_to_i64(rounded, neg, &signed_val)) return 0;
    out->mag = u64_abs_i64(signed_val, &out->neg);
    out->scale = a.scale;
    return 1;
}

static int decimal_div(MDecimal a, MDecimal divisor, MDecimal *out) {
    MU128 num, q;
    uint64_t rem = 0;
    int64_t signed_val = 0;
    int neg = (a.neg != divisor.neg);
    if (divisor.mag == 0) return 0;
    if (!mu128_scale_up(mu128_from_u64(a.mag), divisor.scale, &num)) return 0;
    if (!mu128_div_u64(num, divisor.mag, &q, &rem)) return 0;
    /* Half-away-from-zero without overflowing rem * 2. */
    if (rem >= divisor.mag - rem) {
        if (!mu128_add_u64_checked(q, 1ull, &q)) return 0;
    }
    if (!mu128_to_i64(q, neg, &signed_val)) return 0;
    out->mag = u64_abs_i64(signed_val, &out->neg);
    out->scale = a.scale;
    return 1;
}

static int parse_quantize_scale(const MValue *value, int *scale_out) {
    char tmp[32];
    size_t n, i;
    if (!value || value->tag == MVAL_NONE) {
        *scale_out = 2;
        return 1;
    }
    if (value->tag == MVAL_I64) {
        if (value->as.i64 >= 0 && value->as.i64 <= MONEY_MAX_SCALE) {
            *scale_out = (int)value->as.i64;
            return 1;
        }
        return 0;
    }
    if (value->tag != MVAL_STR || !value->as.str.ptr) return 0;
    n = value->as.str.len;
    if (n == 0 || n >= sizeof(tmp)) return 0;
    memcpy(tmp, value->as.str.ptr, n);
    tmp[n] = '\0';
    if (strcmp(tmp, "1") == 0) { *scale_out = 0; return 1; }
    if (n >= 3 && tmp[0] == '0' && tmp[1] == '.') {
        int zeros = 0;
        for (i = 2; i < n - 1; ++i) {
            if (tmp[i] != '0') return 0;
            zeros++;
        }
        if (tmp[n - 1] != '1') return 0;
        if (zeros + 1 > MONEY_MAX_SCALE) return 0;
        *scale_out = zeros + 1;
        return 1;
    }
    return 0;
}

static int decimal_quantize(MDecimal a, int target_scale, MDecimal *out) {
    MU128 m = mu128_from_u64(a.mag);
    int64_t signed_val = 0;
    if (target_scale > a.scale) {
        if (!mu128_scale_up(m, target_scale - a.scale, &m)) return 0;
    } else if (target_scale < a.scale) {
        if (!mu128_scale_down_round(m, a.scale - target_scale, &m)) return 0;
    }
    if (!mu128_to_i64(m, a.neg, &signed_val)) return 0;
    out->mag = u64_abs_i64(signed_val, &out->neg);
    out->scale = target_scale;
    return 1;
}

int mellowrt_money_syscall(int32_t id, const MValue *args, size_t argc, MValue *out_result) {
    MDecimal a, b, r;
    char cur_a[16], cur_b[16];
    if (!out_result) return 0;
    switch (id) {
    case 38:
        if (argc != 1 && argc != 2) return 0;
        if (!parse_decimal_value(&args[0], 2, &a)) return 0;
        if (argc == 2) {
            if (!currency_from_value(&args[1], cur_a)) return 0;
        } else {
            snprintf(cur_a, 16, "USD");
        }
        *out_result = money_make_decimal(a, cur_a);
        return out_result->tag == MVAL_MAP;
    case 39:
    case 40:
        if (argc != 2) return 0;
        if (!money_parts_decimal(&args[0], &a, cur_a) ||
            !money_parts_decimal(&args[1], &b, cur_b) ||
            !same_currency(cur_a, cur_b))
            return 0;
        if (!decimal_add_sub(a, b, id == 40, &r)) return 0;
        *out_result = money_make_decimal(r, cur_a);
        return out_result->tag == MVAL_MAP;
    case 41:
        if (argc != 2) return 0;
        if (!money_parts_decimal(&args[0], &a, cur_a) ||
            !parse_decimal_value(&args[1], -1, &b))
            return 0;
        if (!decimal_mul(a, b, &r)) return 0;
        *out_result = money_make_decimal(r, cur_a);
        return out_result->tag == MVAL_MAP;
    case 42:
        if (argc != 2) return 0;
        if (!money_parts_decimal(&args[0], &a, cur_a) ||
            !parse_decimal_value(&args[1], -1, &b))
            return 0;
        if (!decimal_div(a, b, &r)) return 0;
        *out_result = money_make_decimal(r, cur_a);
        return out_result->tag == MVAL_MAP;
    case 43: {
        int scale = 2;
        if (argc != 1 && argc != 2) return 0;
        if (!money_parts_decimal(&args[0], &a, cur_a)) return 0;
        if (argc == 2 && !parse_quantize_scale(&args[1], &scale)) return 0;
        if (!decimal_quantize(a, scale, &r)) return 0;
        *out_result = money_make_decimal(r, cur_a);
        return out_result->tag == MVAL_MAP;
    }
    case 44: {
        char amount[64], buf[96];
        if (argc != 1 || !money_parts_decimal(&args[0], &a, cur_a)) return 0;
        format_decimal(a, amount);
        snprintf(buf, sizeof(buf), "%s %s", cur_a, amount);
        *out_result = money_owned_string(buf, strlen(buf));
        return 1;
    }
    case 45: {
        char amount[64];
        if (argc != 1 || !money_parts_decimal(&args[0], &a, cur_a)) return 0;
        (void)cur_a;
        format_decimal(a, amount);
        *out_result = money_owned_string(amount, strlen(amount));
        return 1;
    }
    case 46:
        if (argc != 1 || !money_parts_decimal(&args[0], &a, cur_a)) return 0;
        (void)a;
        *out_result = money_owned_string(cur_a, strlen(cur_a));
        return 1;
    case 47:
    case 48:
    case 49: {
        int cmp = 0;
        if (argc != 2) return 0;
        if (!money_parts_decimal(&args[0], &a, cur_a) ||
            !money_parts_decimal(&args[1], &b, cur_b) ||
            !same_currency(cur_a, cur_b))
            return 0;
        if (!decimal_cmp(a, b, &cmp)) return 0;
        if (id == 47) *out_result = mval_bool(cmp == 0);
        else if (id == 48) *out_result = mval_bool(cmp < 0);
        else *out_result = mval_bool(cmp > 0);
        return 1;
    }
    default:
        return 0;
    }
}
