/* Membership operator (`x in container`, `x not in container`) — syscall 335. */

static int std_contains_syscall(const MValue *args, size_t argc, MValue *out) {
    if (argc != 2) return 0;
    const MValue *needle = &args[0];
    const MValue *hay = &args[1];
    if (hay->tag == MVAL_LIST) {
        for (size_t i = 0; i < hay->as.list.len; ++i) {
            if (std_values_equal(needle, &hay->as.list.items[i])) {
                *out = mval_bool(1);
                return 1;
            }
        }
        *out = mval_bool(0);
        return 1;
    }
    if (hay->tag == MVAL_STR) {
        if (needle->tag != MVAL_STR) {
            *out = mval_bool(0);
            return 1;
        }
        if (needle->as.str.len == 0) {
            *out = mval_bool(1);
            return 1;
        }
        if (needle->as.str.len > hay->as.str.len || !hay->as.str.ptr || !needle->as.str.ptr) {
            *out = mval_bool(0);
            return 1;
        }
        size_t lim = hay->as.str.len - needle->as.str.len;
        for (size_t i = 0; i <= lim; ++i) {
            if (memcmp(hay->as.str.ptr + i, needle->as.str.ptr, needle->as.str.len) == 0) {
                *out = mval_bool(1);
                return 1;
            }
        }
        *out = mval_bool(0);
        return 1;
    }
    if (hay->tag == MVAL_MAP) {
        for (size_t i = 0; i < hay->as.map.len; ++i) {
            if (std_values_equal(needle, &hay->as.map.keys[i])) {
                *out = mval_bool(1);
                return 1;
            }
        }
        *out = mval_bool(0);
        return 1;
    }
    *out = mval_bool(0);
    return 1;
}
